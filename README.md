# 🍊 PES — Orange Problem 2 (OS)

> **Hardhick M Gowda** · `PES1UG24CS179`  
> A Git-like Version Control System built from scratch in C — implementing object storage, tree structures, staging index, commits, and garbage collection concepts.

---

## 📋 Table of Contents

- [Phase 1 — Object Storage](#phase-1--object-storage)
- [Phase 2 — Tree Objects](#phase-2--tree-objects)
- [Phase 3 — Staging Index](#phase-3--staging-index)
- [Phase 4 — Commits & Log](#phase-4--commits--log)
- [Phase 5 — Checkout & Branch Theory](#phase-5--checkout--branch-theory)
- [Phase 6 — Garbage Collection Theory](#phase-6--garbage-collection-theory)

---

## Phase 1 — Object Storage

### ✅ All Tests Passing

![Phase 1 test_objects output](assets/phase1_test_objects.png)

```
PASS: blob storage
PASS: deduplication
PASS: integrity check

All Phase 1 tests passed.
```

### 📁 Sharded Object Directory Structure

![Phase 1 find .pes/objects](assets/phase1_find_objects.png)

Objects are stored in a **2-character sharded** directory structure (like Git), where the first 2 hex characters of the hash form the directory name and the remaining 38 form the filename.

---

## Phase 2 — Tree Objects

### ✅ All Tests Passing

![Phase 2 test_tree output](assets/phase2_test_tree.png)

```
Serialized tree: 139 bytes
PASS: tree serialize/parse roundtrip
PASS: tree deterministic serialization

All Phase 2 tests passed.
```

### 🔬 Raw Tree Object — xxd dump (first 20 lines)

![Phase 2 xxd of tree object](assets/phase2_xxd.png)

Tree objects are binary-serialized with mode, filename, and raw SHA-1 hash for each entry, consistent with Git's internal format.

---

## Phase 3 — Staging Index

### `pes init` → `pes add` → `pes status` Sequence

![Phase 3 pes status output](assets/phase3_status.png)

### 📄 Index File Format

![Phase 3 cat .pes/index](assets/phase3_index.png)

Each index entry stores: `mode  sha1_hash  mtime  size  filename`

---

## Phase 4 — Commits & Log

### 📜 Three-Commit History

![Phase 4 pes log output part 1](assets/phase4_log.png)

![Phase 4 pes log output part 2](assets/phase4_log2.png)

### 📂 Object Store Growth

![Phase 4 find .pes -type f | sort](assets/phase4_find.png)

### 🔗 HEAD & Branch Reference

![Phase 4 cat HEAD and refs/heads/main](assets/phase4_refs.png)

```
$ cat .pes/refs/heads/main
a66f043671fc85526f35552bf5111a7f05cd7c8277461257c3f1a02958cf697f

$ cat .pes/HEAD
ref: refs/heads/main
```

---

## Phase 5 — Checkout & Branch Theory

### Q5.1 — Implementing `pes checkout <branch>`

**What files change in `.pes/`:**

| File | Change |
|------|--------|
| `.pes/HEAD` | Updated to `ref: refs/heads/<branch>` |
| `.pes/index` | Rebuilt from the target commit's tree |
| Working directory | Files created / overwritten / deleted to match |

**What makes it complex:**
- Handling **untracked files** that might be clobbered by the checkout
- **File ↔ directory path transitions** requiring careful ordering of deletions and creations
- The operation must be **atomic** — a crash mid-way must not leave `HEAD` and index out of sync

---

### Q5.2 — Detecting "Dirty Working Directory" Conflicts

**Algorithm (index + object store only, no re-hashing):**

1. For each index entry, call `stat()` on the working file
2. Compare `mtime` and `size` against the stored values — any mismatch = **dirty**
3. Walk the target branch's `commit → tree → blob` chain to find what that path should be
4. If the file is dirty **and** differs between branches → **refuse checkout**

> Metadata comparison (mtime + size) is sufficient; no re-hashing of file contents needed.

---

### Q5.3 — Detached HEAD State

**What happens when committing in detached HEAD:**
- Commits are written normally to the object store
- No branch file (`refs/heads/*`) is updated — only `HEAD` itself advances with each commit
- On switching away, those commits become **unreachable** to normal commands

**Recovery:**
- Via **reflog** — which records every HEAD movement
- Read the old commit hash from the reflog, then run `pes branch <new-branch> <hash>` to create a branch pointing at those commits before GC removes them

---

## Phase 6 — Garbage Collection Theory

### Q6.1 — Finding & Deleting Unreachable Objects

**Algorithm:**

```
1. Start from every branch tip + HEAD
2. BFS/DFS traversal following:
     commit → parent commits
     commit → tree
     tree   → subtrees
     tree   → blobs
3. Collect all visited hashes into a hash set
4. Scan .pes/objects/ — any file whose hash is NOT in the set is unreachable → delete
```

**Data structure:** Hash set (O(1) lookup per object)

**Estimate for 50 branches, 100,000 commits:**

| Item | Count |
|------|-------|
| Commits | ~100,000 |
| Trees (1 per commit avg) | ~100,000 |
| Blobs (1–3 per commit avg) | ~100,000–300,000 |
| **Total objects visited** | **~300,000–500,000** |

---

### Q6.2 — GC Race Condition with Concurrent Commits

**The race condition:**

```
Thread A (GC)                         Thread B (commit)
─────────────────────────────────     ─────────────────────────────────
Scans reachable objects...            Writes new blob to object store
Marks blob as "unreachable"           (not yet referenced by any commit)
Deletes blob ✗                        Writes tree + commit referencing blob
                                      → blob is now GONE → corruption
```

**How Git avoids this:**
- Uses a **grace period** — objects newer than a configurable timestamp threshold (default: **2 weeks**) are **never deleted**, regardless of reachability
- Any blob a concurrent commit might reference will always be young enough to be spared

---

## 🛠 Build & Run

```bash
# Build all
make

# Run Phase 1 tests
make test_objects && ./test_objects

# Run Phase 2 tests
make test_tree && ./test_tree

# Full workflow
./pes init
./pes add <file>
./pes commit -m "message"
./pes log
./pes status
```

---

## 📁 Project Structure

```
.
├── object.c / object.h      # Blob/object storage with SHA-1 + sharding
├── tree.c / tree.h          # Tree object serialization/deserialization
├── index.c / index.h        # Staging area (index file)
├── commit.c / commit.h      # Commit object creation and traversal
├── pes.c                    # Main CLI entry point
├── test_objects.c           # Phase 1 tests
├── test_tree.c              # Phase 2 tests
└── Makefile
```

---

*Built as part of the OS Orange Problem series — PES University, 2024*
