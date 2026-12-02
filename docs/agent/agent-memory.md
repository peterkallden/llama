# Agent memory

Agent memory records remain in the existing scoped memory stores. Conversation
turns and checkpoints are resource records, not memory records; this keeps
session history, reusable memory, and source resources under their existing
retention and authority rules.

## Temporal facts

Every record keeps `created_at` as its registration time. Optional versioned
metadata carries:

- `agent.temporal.v1.observed_at`: when the observation was made;
- `agent.temporal.v1.valid_from`: inclusive start of the fact's validity;
- `agent.temporal.v1.valid_to`: exclusive end of its validity.

The interval is `[valid_from, valid_to)`. Either endpoint may be unknown; the
store does not invent dates. If both are set, `valid_from` must be less than
`valid_to`. Older records without these keys continue to load and are reported
with unknown validity. SQLite, Cozo, and in-memory backends retain the fields
through their existing metadata serialization.

Supersession uses the existing relation graph with `relation="supersedes"`:
the new record is `from`, and the replaced record is `to`. Both endpoints must
have identical scope identity, and cycles are rejected. Relation reads receive
the same scoped query as memory search, so a relation cannot disclose or hide a
record outside the caller's namespace/session/project/turn.

`memory.search` accepts optional `as_of` (Unix seconds) and `history`:

- default/current mode excludes records not yet valid, expired at that time,
  or superseded by a relation already present at that time;
- `history: true` retains expired and superseded records for inspection, but
  still excludes facts whose `valid_from` is after `as_of`;
- recency ranking uses `observed_at` when present, otherwise `created_at`.

Temporal filtering happens before final ranking. `as_of` defaults to the
host's current time; it is not a model-controlled memory scope. New memory
records and corrections still pass through the existing proposal and admission
policy—these fields do not bypass approval.

## Conversation context

The session host writes accepted user turns, completed assistant turns, and
immutable checkpoint revisions through the existing resource store. Internal
`agent.context.*` records are scoped to namespace/session and excluded from
ordinary resource candidates. A persistent resource backend supports restore
after daemon restart; in-memory storage is transient. Reset begins a new
conversation epoch without deleting older durable records.

Checkpoint summaries are orientation only. They refer to immutable source
turns and are validated against source handles and a content fingerprint.
Verbatim user instructions remain host-retained evidence and are rendered
exactly when needed; generated summaries cannot grant them new authority.


## Search relevance and evidence

A nonempty text/embedding query requires positive direct similarity or a visible one-hop memory-relation match. Importance, record confidence and recency only rank supported candidates; they cannot create a topic match. An empty query without an embedding retains browse behavior, and `memory.inspect` still uses the scoped list API. Generic constraints supplied by existing policy overlays are not reclassified as topic matches.

The in-memory, Cozo and SQLite stores share candidate scoring. Scope and temporal eligibility apply before relation propagation and result limiting. Both relation endpoints must be visible. Expired, future and superseded records cannot seed current results; `history=true` retains historical records but does not admit future validity. Relation creation timestamps are preserved and checked against `as_of`. `supersedes` retains its lifecycle filtering; explicit history reads may use its links as historical context, without endorsing replaced claims. Search uses the existing one-hop expansion; this change does not add recursive graph traversal or merge memory relations with the project context graph.

Search results retain `memory`, `score` and `provenance`. Computed matches additionally expose `match`: text/embedding/relations/browse basis, direct/graph/recency scores, bounded matched terms and up to eight supporting relation records. `establishes_truth` is false. These fields explain retrieval, not assertion correctness or calibrated confidence. Existing validity/source metadata and proposal/admission rules remain unchanged. No new learning, persistence or promotion path is created.
