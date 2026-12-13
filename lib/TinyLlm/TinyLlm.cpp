#include "TinyLlm.h"

#include <cmath>
#include <cstdlib>
#include <cstring>

namespace {
constexpr int BOS = 1;
constexpr int EOS = 2;

inline uint16_t toBf16(float f) {
  uint32_t u;
  memcpy(&u, &f, 4);
  return static_cast<uint16_t>((u + 0x7FFF + ((u >> 16) & 1)) >> 16);  // round to nearest even
}
inline float fromBf16(uint16_t h) {
  const uint32_t u = static_cast<uint32_t>(h) << 16;
  float f;
  memcpy(&f, &u, 4);
  return f;
}

void rmsnorm(float* o, const float* x, const float* w, int n) {
  float ss = 0;
  for (int j = 0; j < n; j++) ss += x[j] * x[j];
  ss = 1.0f / sqrtf(ss / n + 1e-5f);
  for (int j = 0; j < n; j++) o[j] = w[j] * (ss * x[j]);
}

void softmax(float* x, int n) {
  float maxVal = x[0];
  for (int i = 1; i < n; i++) maxVal = x[i] > maxVal ? x[i] : maxVal;
  float sum = 0;
  for (int i = 0; i < n; i++) sum += (x[i] = expf(x[i] - maxVal));
  for (int i = 0; i < n; i++) x[i] /= sum;
}

// out(d) = W(d,n) @ x(n)
void matmul(float* out, const float* x, const float* w, int n, int d) {
  for (int i = 0; i < d; i++) {
    const float* row = w + static_cast<size_t>(i) * n;
    float v = 0;
    for (int j = 0; j < n; j++) v += row[j] * x[j];
    out[i] = v;
  }
}
}  // namespace

TinyLlm::~TinyLlm() {
  free(tokOffsets);
  free(x);
  free(keyCache);
  free(valueCache);
}

bool TinyLlm::begin(const uint8_t* blob, size_t blobBytes) {
  uint32_t modelBytes, tokBytes;
  if (blobBytes < 16 || memcmp(blob, "X4LLM001", 8) != 0) return false;
  memcpy(&modelBytes, blob + 8, 4);
  memcpy(&tokBytes, blob + 12, 4);
  if (16ull + modelBytes + tokBytes > blobBytes || modelBytes < sizeof(Config)) return false;
  const uint8_t* model = blob + 16;
  memcpy(&c, model, sizeof(Config));
  const bool shared = c.vocabSize > 0;
  c.vocabSize = abs(c.vocabSize);
  if (c.dim <= 0 || c.nHeads <= 0 || c.nKvHeads <= 0 || c.vocabSize <= 0 || c.dim % c.nHeads) return false;
  headSize = c.dim / c.nHeads;
  kvDim = c.dim * c.nKvHeads / c.nHeads;

  // Weight layout as in llama2.c memory_map_weights().
  const float* p = reinterpret_cast<const float*>(model + sizeof(Config));
  const size_t L = c.nLayers, D = c.dim, H = c.hiddenDim;
  tokenEmbedding = p, p += c.vocabSize * D;
  rmsAtt = p, p += L * D;
  wq = p, p += L * D * D;
  wk = p, p += L * D * kvDim;
  wv = p, p += L * D * kvDim;
  wo = p, p += L * D * D;
  rmsFfn = p, p += L * D;
  w1 = p, p += L * D * H;
  w2 = p, p += L * H * D;
  w3 = p, p += L * D * H;
  rmsFinal = p, p += D;
  p += c.seqLen * headSize;  // legacy freq_cis_real/imag
  wcls = shared ? tokenEmbedding : p;
  if (!shared) p += c.vocabSize * D;
  if (reinterpret_cast<const uint8_t*>(p) > model + modelBytes) return false;

  // Tokenizer: [i32 maxTokenLength] then per token [f32 score][i32 len][bytes].
  tok = model + modelBytes;
  tokOffsets = static_cast<uint32_t*>(malloc(c.vocabSize * sizeof(uint32_t)));
  if (!tokOffsets) return false;
  uint32_t off = 4;
  for (int i = 0; i < c.vocabSize; i++) {
    int32_t len;
    if (off + 8 > tokBytes) return false;
    memcpy(&len, tok + off + 4, 4);
    if (len < 0 || off + 8 + len > tokBytes) return false;
    tokOffsets[i] = off;
    off += 8 + len;
  }

  // One block for every float buffer; KV cache split in two to ease fragmentation.
  const size_t floats = 3 * D + 2 * H + D + c.nHeads * MAX_SEQ + c.vocabSize;
  x = static_cast<float*>(malloc(floats * sizeof(float)));
  const size_t kvEntries = L * MAX_SEQ * kvDim;
  keyCache = static_cast<uint16_t*>(malloc(kvEntries * sizeof(uint16_t)));
  valueCache = static_cast<uint16_t*>(malloc(kvEntries * sizeof(uint16_t)));
  if (!x || !keyCache || !valueCache) return false;
  xb = x + D;
  xb2 = xb + D;
  hb = xb2 + D;
  hb2 = hb + H;
  q = hb2 + H;
  att = q + D;
  logits = att + c.nHeads * MAX_SEQ;
  return true;
}

const char* TinyLlm::piece(int token, size_t& n) const {
  int32_t len;
  memcpy(&len, tok + tokOffsets[token] + 4, 4);
  n = static_cast<size_t>(len);
  return reinterpret_cast<const char*>(tok + tokOffsets[token] + 8);
}

int TinyLlm::lookup(const char* s, size_t n) const {
  for (int i = 0; i < c.vocabSize; i++) {
    size_t len;
    const char* p = piece(i, len);
    if (len == n && memcmp(p, s, n) == 0) return i;
  }
  return -1;
}

bool TinyLlm::start(const std::string& prompt, uint32_t seed) {
  rng = seed ? seed : 1;
  promptLen = 0;
  tokens[promptLen++] = BOS;
  if (!prompt.empty()) {
    // SentencePiece-style: a leading space token, then one token per UTF-8 char (or byte fallback).
    const int space = lookup(" ", 1);
    if (space >= 0) tokens[promptLen++] = space;
    for (size_t i = 0; i < prompt.size();) {
      size_t n = 1;
      const auto b = static_cast<unsigned char>(prompt[i]);
      if (b >= 0xC0) n = b >= 0xF0 ? 4 : b >= 0xE0 ? 3 : 2;
      if (i + n > prompt.size()) n = prompt.size() - i;
      const int id = lookup(prompt.data() + i, n);
      if (id >= 0) {
        if (promptLen >= MAX_SEQ) return false;
        tokens[promptLen++] = id;
      } else {
        for (size_t k = 0; k < n; k++) {  // byte tokens <0x00>.. live at ids 3..258
          if (promptLen >= MAX_SEQ) return false;
          tokens[promptLen++] = static_cast<unsigned char>(prompt[i + k]) + 3;
        }
      }
      i += n;
    }
    // Greedy BPE: merge the best-scoring adjacent pair until none is in the vocab.
    std::string buf;
    while (true) {
      float best = -1e10f;
      int bestId = -1, bestIdx = -1;
      for (int i = 1; i + 1 < promptLen; i++) {  // i=0 is BOS
        size_t n1, n2;
        const char* p1 = piece(tokens[i], n1);
        const char* p2 = piece(tokens[i + 1], n2);
        buf.assign(p1, n1).append(p2, n2);
        const int id = lookup(buf.data(), buf.size());
        if (id < 0) continue;
        float score;
        memcpy(&score, tok + tokOffsets[id], 4);
        if (score > best) best = score, bestId = id, bestIdx = i;
      }
      if (bestIdx < 0) break;
      tokens[bestIdx] = bestId;
      for (int i = bestIdx + 1; i + 1 < promptLen; i++) tokens[i] = tokens[i + 1];
      promptLen--;
    }
  }
  pos = 0;
  current = tokens[0];
  return true;
}

void TinyLlm::forward(int token) {
  const int D = c.dim, H = c.hiddenDim, kvMul = c.nHeads / c.nKvHeads;
  memcpy(x, tokenEmbedding + static_cast<size_t>(token) * D, D * sizeof(float));

  for (int l = 0; l < c.nLayers; l++) {
    rmsnorm(xb, x, rmsAtt + l * D, D);
    float* k = xb2;  // scratch: xb2 is free until the attention output
    float* v = hb;   // scratch: hb is free until the FFN
    matmul(q, xb, wq + static_cast<size_t>(l) * D * D, D, D);
    matmul(k, xb, wk + static_cast<size_t>(l) * D * kvDim, D, kvDim);
    matmul(v, xb, wv + static_cast<size_t>(l) * D * kvDim, D, kvDim);

    // RoPE
    for (int i = 0; i < D; i += 2) {
      const int headDim = i % headSize;
      const float val = pos * (1.0f / powf(10000.0f, headDim / static_cast<float>(headSize)));
      const float fcr = cosf(val), fci = sinf(val);
      for (int which = 0; which < (i < kvDim ? 2 : 1); which++) {
        float* vec = which == 0 ? q : k;
        const float v0 = vec[i], v1 = vec[i + 1];
        vec[i] = v0 * fcr - v1 * fci;
        vec[i + 1] = v0 * fci + v1 * fcr;
      }
    }
    uint16_t* kc = keyCache + static_cast<size_t>(l) * MAX_SEQ * kvDim;
    uint16_t* vc = valueCache + static_cast<size_t>(l) * MAX_SEQ * kvDim;
    for (int i = 0; i < kvDim; i++) {
      kc[pos * kvDim + i] = toBf16(k[i]);
      vc[pos * kvDim + i] = toBf16(v[i]);
    }

    // Multi-head attention
    for (int h = 0; h < c.nHeads; h++) {
      const float* qh = q + h * headSize;
      float* a = att + h * MAX_SEQ;
      const int kvOff = (h / kvMul) * headSize;
      for (int t = 0; t <= pos; t++) {
        const uint16_t* kt = kc + t * kvDim + kvOff;
        float score = 0;
        for (int i = 0; i < headSize; i++) score += qh[i] * fromBf16(kt[i]);
        a[t] = score / sqrtf(static_cast<float>(headSize));
      }
      softmax(a, pos + 1);
      float* out = xb + h * headSize;
      memset(out, 0, headSize * sizeof(float));
      for (int t = 0; t <= pos; t++) {
        const uint16_t* vt = vc + t * kvDim + kvOff;
        for (int i = 0; i < headSize; i++) out[i] += a[t] * fromBf16(vt[i]);
      }
    }
    matmul(xb2, xb, wo + static_cast<size_t>(l) * D * D, D, D);
    for (int i = 0; i < D; i++) x[i] += xb2[i];

    // SwiGLU FFN
    rmsnorm(xb, x, rmsFfn + l * D, D);
    matmul(hb, xb, w1 + static_cast<size_t>(l) * D * H, D, H);
    matmul(hb2, xb, w3 + static_cast<size_t>(l) * D * H, D, H);
    for (int i = 0; i < H; i++) hb[i] = hb[i] * (1.0f / (1.0f + expf(-hb[i]))) * hb2[i];
    matmul(xb, hb, w2 + static_cast<size_t>(l) * H * D, H, D);
    for (int i = 0; i < D; i++) x[i] += xb[i];
  }
  rmsnorm(x, x, rmsFinal, D);
  matmul(logits, x, wcls, D, c.vocabSize);
}

int TinyLlm::sample(float temperature) {
  int best = 0;
  for (int i = 1; i < c.vocabSize; i++) best = logits[i] > logits[best] ? i : best;
  if (temperature <= 0) return best;
  for (int i = 0; i < c.vocabSize; i++) logits[i] /= temperature;
  softmax(logits, c.vocabSize);
  rng ^= rng << 13, rng ^= rng >> 17, rng ^= rng << 5;  // xorshift32
  const float r = (rng >> 8) / 16777216.0f;
  float cdf = 0;
  for (int i = 0; i < c.vocabSize; i++) {
    if (r < (cdf += logits[i])) return i;
  }
  return best;
}

bool TinyLlm::next(std::string& out, float temperature) {
  while (pos < MAX_SEQ - 1 && pos < c.seqLen - 1) {
    forward(current);
    const int prev = current;
    current = pos + 1 < promptLen ? tokens[pos + 1] : sample(temperature);
    pos++;
    if (current == BOS || current == EOS) return false;
    size_t n;
    const char* p = piece(current, n);
    if (prev == BOS && n > 0 && p[0] == ' ') p++, n--;  // SentencePiece strips the leading space
    unsigned int byte;
    char hex[8] = {};
    if (n == 6 && p[0] == '<' && p[1] == '0' && p[2] == 'x' && p[5] == '>') {
      memcpy(hex, p, 6);
      if (sscanf(hex, "<0x%02X>", &byte) == 1) {
        out += static_cast<char>(byte);
        return true;
      }
    }
    out.append(p, n);
    return true;
  }
  return false;
}
