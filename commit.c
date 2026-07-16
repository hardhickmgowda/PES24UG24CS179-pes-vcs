//commit.c — Commit creation and history traversal
//
// Commit object format (stored as text, one field per line):
//
//   tree <64-char-hex-hash>
//   parent <64-char-hex-hash>        ← omitted for the first commit
//   author <name> <unix-timestamp>
//   committer <name> <unix-timestamp>
//
//   <commit message>
//
// Note: there is a blank line between the headers and the message.
//
// PROVIDED functions: commit_parse, commit_serialize, commit_walk, head_read, head_update
// TODO functions:     commit_create

#include "commit.h"
#include "index.h"
#include "tree.h"
#include "util.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <inttypes.h>
#include <time.h>
#include <unistd.h>
#include <fcntl.h>

// Forward declarations (implemented in object.c)
int object_write(ObjectType type, const void *data, size_t len, ObjectID *id_out);
int object_read(const ObjectID *id, ObjectType *type_out, void **data_out, size_t *len_out);

// ─── PROVIDED ────────────────────────────────────────────────────────────────

// Parse raw commit data into a Commit struct.
int commit_parse(const void *data, size_t len, Commit *commit_out) {
    (void)len;
    const char *p = (const char *)data;
    char hex[HASH_HEX_SIZE + 1];

    // "tree <hex>\n"
    if (sscanf(p, "tree %64s\n", hex) != 1) return -1;
    if (hex_to_hash(hex, &commit_out->tree) != 0) return -1;
    p = strchr(p, '\n') + 1;

    // optional "parent <hex>\n"
    if (strncmp(p, "parent ", 7) == 0) {
        if (sscanf(p, "parent %64s\n", hex) != 1) return -1;
        if (hex_to_hash(hex, &commit_out->parent) != 0) return -1;
        commit_out->has_parent = 1;
        p = strchr(p, '\n') + 1;
    } else {
        commit_out->has_parent = 0;
    }

    // "author <name> <timestamp>\n"
    char author_buf[256];
    uint64_t ts;
    if (sscanf(p, "author %255[^\n]\n", author_buf) != 1) return -1;
    // split off trailing timestamp
    char *last_space = strrchr(author_buf, ' ');
    if (!last_space) return -1;
    ts = (uint64_t)strtoull(last_space + 1, NULL, 10);
    *last_space = '\0';
    snprintf(commit_out->author, sizeof(commit_out->author), "%s", author_buf);
    commit_out->timestamp = ts;
    p = strchr(p, '\n') + 1;  // skip author line
    p = strchr(p, '\n') + 1;  // skip committer line
    p = strchr(p, '\n') + 1;  // skip blank line

    snprintf(commit_out->message, sizeof(commit_out->message), "%s", p);
    return 0;
}

// Serialize a Commit struct to the text format.
// Caller must free(*data_out).
int commit_serialize(const Commit *commit, void **data_out, size_t *len_out) {
    char tree_hex[HASH_HEX_SIZE + 1];
    char parent_hex[HASH_HEX_SIZE + 1];
    hash_to_hex(&commit->tree, tree_hex);

    char buf[8192];
    int n = 0;
    n += snprintf(buf + n, sizeof(buf) - n, "tree %s\n", tree_hex);
    if (commit->has_parent) {
        hash_to_hex(&commit->parent, parent_hex);
        n += snprintf(buf + n, sizeof(buf) - n, "parent %s\n", parent_hex);
    }
    n += snprintf(buf + n, sizeof(buf) - n,
                  "author %s %" PRIu64 "\n"
                  "committer %s %" PRIu64 "\n"
                  "\n"
                  "%s",
                  commit->author, commit->timestamp,
                  commit->author, commit->timestamp,
                  commit->message);

    *data_out = malloc(n + 1);
    if (!*data_out) return -1;
    memcpy(*data_out, buf, n + 1);
    *len_out = (size_t)n;
    return 0;
}

// Walk commit history from HEAD to the root.
int commit_walk(commit_walk_fn callback, void *ctx) {
    ObjectID id;
    if (head_read(&id) != 0) return -1;

    while (1) {
        ObjectType type;
        void *raw;
        size_t raw_len;
        if (object_read(&id, &type, &raw, &raw_len) != 0) return -1;

        Commit c;
        int rc = commit_parse(raw, raw_len, &c);
        free(raw);
        if (rc != 0) return -1;

        callback(&id, &c, ctx);

        if (!c.has_parent) break;
        id = c.parent;
    }
    return 0;
}

// Read .pes/HEAD and resolve which file the branch pointer lives in.
//
// The first (newline-stripped) line of HEAD is copied into `line_out`.
// If HEAD is symbolic ("ref: refs/heads/main"), `ref_path_out` receives the
// path to that ref file (e.g. ".pes/refs/heads/main") and *is_symbolic is 1.
// For a detached HEAD (a raw hash), *is_symbolic is 0.
// Returns 0 on success, -1 if HEAD cannot be read.
static int head_resolve(char *line_out, size_t line_size,
                        char *ref_path_out, size_t ref_size,
                        int *is_symbolic) {
    FILE *f = fopen(HEAD_FILE, "r");
    if (!f) return -1;
    if (!fgets(line_out, (int)line_size, f)) { fclose(f); return -1; }
    fclose(f);
    line_out[strcspn(line_out, "\r\n")] = '\0';

    if (strncmp(line_out, "ref: ", 5) == 0) {
        snprintf(ref_path_out, ref_size, "%s/%s", PES_DIR, line_out + 5);
        *is_symbolic = 1;
    } else {
        *is_symbolic = 0;
    }
    return 0;
}

// Read the current HEAD commit hash.
int head_read(ObjectID *id_out) {
    char line[512];
    char ref_path[512];
    int is_symbolic;
    if (head_resolve(line, sizeof(line), ref_path, sizeof(ref_path), &is_symbolic) != 0)
        return -1;

    if (is_symbolic) {
        FILE *f = fopen(ref_path, "r");
        if (!f) return -1; // Branch exists but has no commits yet
        if (!fgets(line, sizeof(line), f)) { fclose(f); return -1; }
        fclose(f);
        line[strcspn(line, "\r\n")] = '\0';
    }
    return hex_to_hash(line, id_out);
}

// Update the current branch ref to point to a new commit atomically.
int head_update(const ObjectID *new_commit) {
    char line[512];
    char ref_path[512];
    int is_symbolic;
    if (head_resolve(line, sizeof(line), ref_path, sizeof(ref_path), &is_symbolic) != 0)
        return -1;

    const char *target_path = is_symbolic ? ref_path : HEAD_FILE; // else: detached HEAD

    char hex[HASH_HEX_SIZE + 1];
    hash_to_hex(new_commit, hex);

    char buf[HASH_HEX_SIZE + 2];
    int n = snprintf(buf, sizeof(buf), "%s\n", hex);

    return atomic_write_file(target_path, buf, (size_t)n);
}

// ─── TODO: Implement these ───────────────────────────────────────────────────

// Create a new commit from the current staging area.
//
// HINTS - Useful functions to call:
//   - tree_from_index   : writes the directory tree and gets the root hash
//   - head_read         : gets the parent commit hash (if any)
//   - pes_author        : retrieves the author name string (from pes.h)
//   - time(NULL)        : gets the current unix timestamp
//   - commit_serialize  : converts the filled Commit struct to a text buffer
//   - object_write      : saves the serialized text as OBJ_COMMIT
//   - head_update       : moves the branch pointer to your new commit
//
// Returns 0 on success, -1 on error.
int commit_create(const char *message, ObjectID *commit_id_out) {
    // 1. Build tree from index
    ObjectID tree_id;
    if (tree_from_index(&tree_id) != 0) return -1;

    // 2. Build the commit struct
    Commit c;
    memset(&c, 0, sizeof(c));
    c.tree = tree_id;
    c.timestamp = (uint64_t)time(NULL);
    strncpy(c.author, pes_author(), sizeof(c.author) - 1);
    strncpy(c.message, message, sizeof(c.message) - 1);

    // 3. Try to read parent
    c.has_parent = (head_read(&c.parent) == 0) ? 1 : 0;

    // 4. Serialize and store
    void *data; size_t dlen;
    if (commit_serialize(&c, &data, &dlen) != 0) return -1;
    int rc = object_write(OBJ_COMMIT, data, dlen, commit_id_out);
    free(data);
    if (rc != 0) return -1;

    // 5. Update HEAD
    return head_update(commit_id_out);
}
