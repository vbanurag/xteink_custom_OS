// Host check for lib/TinyLlm: greedy generation must be deterministic and
// produce readable English from stories260K.
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <vector>

#include "TinyLlm.h"

static std::string generate(const std::vector<uint8_t>& blob, const char* prompt, int steps, float temp) {
  TinyLlm llm;
  assert(llm.begin(blob.data(), blob.size()));
  assert(llm.start(prompt, 42));
  std::string out;
  while (llm.position() < steps - 1 && llm.next(out, temp)) {
  }
  return out;
}

int main(int argc, char** argv) {
  std::ifstream f(argv[1], std::ios::binary);
  const std::vector<uint8_t> blob((std::istreambuf_iterator<char>(f)), {});
  const char* prompt = argc > 2 ? argv[2] : "";
  const int steps = argc > 3 ? atoi(argv[3]) : 100;

  const std::string a = generate(blob, prompt, steps, 0.0f);
  assert(a == generate(blob, prompt, steps, 0.0f));          // greedy is deterministic
  assert(a.rfind(prompt, 0) == 0);                           // output starts with the prompt
  std::vector<uint8_t> bad(blob);
  bad[0] = 'Z';
  TinyLlm rejected;
  assert(!rejected.begin(bad.data(), bad.size()));           // bad magic is refused
  printf("greedy: %s\n\nsampled: %s\n", a.c_str(), generate(blob, prompt, steps, 0.8f).c_str());
}
