# Memory

```mermaid
flowchart TB
  S[static: TCB table, idle and service stacks] --- U[caller supplied: task stacks, queue buffers]
  U --> P[pool: fixed blocks, O 1]
  U --> H[heap: first fit, coalescing, O n]
```

The kernel allocates nothing dynamically and does not use the C heap.

**Pools** detect double and foreign frees with a bitmap. **Heap** blocks are 8-byte aligned;
`nx_heap_stats` reports free bytes, the lowest ever, the largest block and the block count
(fragmentation). Invalid frees are detected by a tag, which catches mistakes but not corruption.

## Stack protection

Lowest addresses first: `[32-byte MPU guard][4 canary words][usable stack]`.

- The MPU guard of the running task faults at the first access (tested: `fault_stack`).
- At each switch-out the canary and saved SP are checked (panic).
- `nx_diag_task` reports the high-water mark from the fill pattern.

**Limits:** a single frame larger than 32 bytes can jump over the guard; the main (exception) stack is
not guarded; tasks run privileged, so this is bug detection, not isolation.
