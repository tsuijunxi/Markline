// Compile this test with a second, renamed copy of the dense grammar.
#ifdef NDEBUG
#error "Build this verification with assertions enabled."
#endif
#include "runtime/src/language.h"
#include <assert.h>
#include <stdio.h>
const TSLanguage *packed_grammar(void);
const TSLanguage *dense_grammar(void);
int main(void) {
  const TSLanguage *old = dense_grammar(), *packed = packed_grammar();
  assert(old->parse_table && !packed->parse_table);
  assert(old->state_count == packed->state_count && old->symbol_count == packed->symbol_count);
  assert(old->large_state_count == packed->large_state_count);
  assert(old->token_count == packed->token_count);
  unsigned valid = 0;
  for (unsigned i = 0; i < old->state_count; i++) {
    for (unsigned j = 0; j < old->symbol_count; j++) {
      uint16_t a = ts_language_lookup(old,i,j), b = ts_language_lookup(packed,i,j);
      if (a != b) { fprintf(stderr, "Mismatch at %u,%u\n",i,j); return 1; }
    }
    LookaheadIterator a = ts_language_lookaheads(old,i), b = ts_language_lookaheads(packed,i);
    while (ts_lookahead_iterator__next(&a)) {
      assert(ts_lookahead_iterator__next(&b));
      assert(a.symbol==b.symbol && a.table_value==b.table_value);
      assert(a.next_state==b.next_state && a.action_count==b.action_count);
      valid++;
    }
    assert(!ts_lookahead_iterator__next(&b));
  }
  printf("OK %u cells, %u lookaheads\n",old->state_count*old->symbol_count,valid);
}
