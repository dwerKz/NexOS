# Synchronization and communication

Every object hands the token, lock or item directly to the best waiter. A woken task never retries,
so a timeout and a signal on the same tick cannot both win.

## Priority inheritance

```mermaid
sequenceDiagram
  participant L as Low
  participant M as Medium
  participant H as High
  L->>L: lock
  H->>L: lock (blocks) - Low inherits High
  Note over M: ready but cannot preempt
  L->>H: unlock - hand over, Low drops back
  H->>H: run, unlock
  M->>M: run
```

Inheritance is transitive. A waiter that times out or is suspended removes its boost.

Measured by `applications/priority_inversion` (QEMU). `#` = holds the CPU, `-` = blocked on the mutex, one column per tick:

```
== without-inheritance
   low |###..............................#######....................
medium |...##############################...........................
  high |..--------------------------------------....................
== with-inheritance
   low |##########..................................................
medium |..........##############################....................
  high |..--------..................................................
  tick 2: low priority -> 4
  tick 10: low priority -> 2
```

High was blocked **38 ticks without** inheritance and **8 with** it.

## Message queue

```mermaid
flowchart LR
  S[sender] -->|receiver waiting| R[copy straight to receiver]
  S -->|room| B[(ring buffer)]
  S -->|full| W[block on senders list]
  B --> R2[receiver] -->|slot freed| W
```

Copies happen with kernel interrupts masked, so large items raise interrupt latency. Send pointers to
pool blocks for big payloads. Mailbox = one-slot queue with overwrite; notification = one word per
task; shared memory = bytes guarded by a mutex.

## Deadlocks

A lock that would close a cycle records a trace event and calls the deadlock hook, then blocks as
asked. `nx_diag_find_deadlock` and `nx_diag_find_stuck` report; nothing is recovered automatically.
