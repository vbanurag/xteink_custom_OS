#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

// Minimal llama2.c inference (github.com/karpathy/llama2.c run.c) for tiny
// models such as stories260K. Weights and tokenizer are read in place from a
// memory-mapped blob; only the activations and the KV cache use heap.
//
// Blob layout: "X4LLM001" | u32 modelBytes | u32 tokBytes | model.bin | tok.bin
// (model.bin / tok.bin exactly as llama2.c exports them).
class TinyLlm {
 public:
  // Context cap: bounds the KV cache (layers * 2 * MAX_SEQ * kvDim * 2 bytes = 80 KB for stories260K).
  static constexpr int MAX_SEQ = 128;

  ~TinyLlm();
  // False on a bad blob or out of memory; the blob must outlive this object.
  bool begin(const uint8_t* blob, size_t blobBytes);
  // Encodes BOS + prompt; returns false if it does not fit MAX_SEQ.
  bool start(const std::string& prompt, uint32_t seed);
  // Generates one token and appends its text to `out`. Returns false at end of story or context.
  // temperature 0 = greedy.
  bool next(std::string& out, float temperature);
  int position() const { return pos; }

 private:
  struct Config {
    int32_t dim, hiddenDim, nLayers, nHeads, nKvHeads, vocabSize, seqLen;
  };
  void forward(int token);
  int sample(float temperature);
  int lookup(const char* s, size_t n) const;
  const char* piece(int token, size_t& n) const;

  Config c{};
  // Weights (in the mapped blob).
  const float *tokenEmbedding = nullptr, *rmsAtt = nullptr, *wq = nullptr, *wk = nullptr, *wv = nullptr,
              *wo = nullptr, *rmsFfn = nullptr, *w1 = nullptr, *w2 = nullptr, *w3 = nullptr, *rmsFinal = nullptr,
              *wcls = nullptr;
  // Tokenizer (in the mapped blob): offset of each [score f32][len i32][bytes] record.
  const uint8_t* tok = nullptr;
  uint32_t* tokOffsets = nullptr;
  // Activations and bf16 KV cache.
  float *x = nullptr, *xb = nullptr, *xb2 = nullptr, *hb = nullptr, *hb2 = nullptr, *q = nullptr, *att = nullptr,
        *logits = nullptr;
  uint16_t* keyCache = nullptr;
  uint16_t* valueCache = nullptr;
  int kvDim = 0, headSize = 0;

  int tokens[MAX_SEQ] = {};
  int promptLen = 0, pos = 0, current = 0;
  uint32_t rng = 1;
};
