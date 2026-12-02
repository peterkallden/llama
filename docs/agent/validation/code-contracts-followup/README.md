# Contract collection follow-up - 2026-12-02

## Observed gaps and correction

The live Codex evaluation at source baseline `90633c91e4` returned only two same-line validation candidates from `common_plan_read_projection`, although its initial budget/offset guard and final paging guard span several lines. It returned no documentation candidates because the implementation has no adjacent comment; the relevant comment is on the declaration in `plan-context.h`.

The existing contract projection now collects bounded multiline guard spans, masks comments and literals before guard matching, and preserves each candidate's source range and rows. Nested blocks/control statements are left unclassified rather than attributing nested exits to the parent guard. These are lexical candidates, not verified invariants.

The existing symbol provider optionally resolves repository-local clangd declaration links. Contract documentation collection opts into this lookup, uses the existing scoped reader, and retains declaration/implementation provenance separately. Header names and overload matches are not guessed. Only the adjacent comment block is selected, excluding comments belonging to earlier declarations in the same source window. Ordinary symbol requests and documentation opt-out do not request declaration lookup.

## Verification

CPU/Cozo build passed with eight jobs and the existing ccache. Final focused CTests: **10 passed, zero failed, zero skipped**; see `ctest.txt`.

- Source projection tests cover multiline/braced and unbraced guards, blank lines, sibling exits, comments, raw strings, nested lambdas/loops, scan limits and adjacent comment blocks.
- Clangd protocol tests cover optional lookup, LocationLink arrays, singleton Location, null result, unsupported method and rejection of an outside-repository declaration. A rejected or unavailable optional link does not discard the symbol result.
- The isolated MCP smoke uses real clangd, separate Cozo stores, a long function and an overloaded header declaration. It finds the deep assertion at line 25, both multiline guards and the correct header comment, excluding the other overload. Documentation opt-out skips declaration acquisition. Existing excerpt/test options, resource paging and JSON behavior remain covered.
- Existing adapter, catalog, plan, MCP modern/Apps, reference and context tests pass in the same selection.

An additional isolated stdio MCP run reads the actual repository with its real compilation command for `plan-context.cpp`. It finds validation spans 538-540, 570, 604 and 605-609, plus header comment lines 25-26 through the declaration link. The preceding unrelated comment is excluded. The target source remained unchanged during the query; see `repository-result.json`. This one-unit diagnostic is not a full-project index-coverage claim. No model inference was used.

## Bounds and remaining interpretation

Function source collection still caps at 200 lines. Each guard scan caps at 16 lines/4096 bytes; limit metadata is explicit. Complex syntax, macros, inactive compilation and general control flow are not resolved by this lexical collection. Declaration lookup caps at four symbols/four locations per symbol; header reads cap at two linked locations and eight preceding lines each. Missing, unsupported, rejected, malformed or capped declaration information is reported without adding arbitrary filesystem access. Reads are not an atomic multi-file snapshot.
