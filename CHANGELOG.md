# Changelog

## Unreleased

- **Breaking change.** The ring buffer and queue now use the `fsm_` prefix.
  Include `fsm_ring_buffer.h` and `fsm_queue.h` and compile `fsm_ring_buffer.c`.
  Replace `kaos_ring_*` and `kaos_queue_*` with `fsm_ring_*` and `fsm_queue_*`
  in function and type names. Rebuild all callers.
