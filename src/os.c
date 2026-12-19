#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <sys/stat.h>
#include <errno.h>
#include "os.h"
#include "vm.h"

#define INPUT_SIZE 128
#define FILE_CONTENT_SIZE 1024

// ----- In-Memory File System Definitions -----
#define MAX_FS_NODES   64    // Maximum number of file system nodes.
#define MAX_CHILDREN   16    // Maximum children per directory.
#define NAME_SIZE      32    // Maximum length for file/directory names.

typedef enum { FS_DIR, FS_FILE } fs_type_t;

typedef struct fs_node {
    char name[NAME_SIZE];          // Node name.
    fs_type_t type;                // FS_DIR or FS_FILE.
    int parent;                    // Parent index (-1 for root).
    int children[MAX_CHILDREN];    // Children indices (if directory).
    int num_children;              // Number of children.
    char content[FILE_CONTENT_SIZE]; // File content (empty for directories).
} fs_node_t;

// Global variables for file system state.
static fs_node_t fs_nodes[MAX_FS_NODES];
static int fs_node_count = 0;
static int current_dir = 0;  // Current directory index.

// A flag to indicate whether the OS state has been initialized.
static int os_state_initialized = 0;

// Global variable for reload path (if provided via command-line).
// If non-empty, run_os will attempt to load state from it.
char reload_path[256] = "";

// Initialize the file system with a root directory.
static void fs_init(void) {
    fs_node_count = 0;
    current_dir = 0;
    strncpy(fs_nodes[0].name, "/", NAME_SIZE);
    fs_nodes[0].type = FS_DIR;
    fs_nodes[0].parent = -1;
    fs_nodes[0].num_children = 0;
    fs_nodes[0].content[0] = '\0';
    for (int i = 0; i < MAX_CHILDREN; i++) {
        fs_nodes[0].children[i] = -1;
    }
    fs_node_count = 1;
    os_state_initialized = 1;
}

// Save the current OS state (file system) to a file with our custom format.
// The file begins with a magic header "OSSTATE" (7 bytes), followed by version (int),
// then fs_node_count, current_dir, and the entire fs_nodes array.
int save_state(const char *filename) {
    // Ensure the "states" directory exists.
    struct stat st = {0};
    if (stat("states", &st) == -1) {
#ifdef _WIN32
        _mkdir("states");
#else
        if (mkdir("states", 0755) == -1) {
            perror("mkdir");
            return -1;
        }
#endif
    }

    FILE *f = fopen(filename, "wb");
    if (!f) {
        perror("fopen for save_state");
        return -1;
    }
    const char header[7] = {'O', 'S', 'S', 'T', 'A', 'T', 'E'};
    int version = 1;
    int ok = fwrite(header, sizeof(char), 7, f) == 7 &&
             fwrite(&version, sizeof(int), 1, f) == 1 &&
             fwrite(&fs_node_count, sizeof(int), 1, f) == 1 &&
             fwrite(&current_dir, sizeof(int), 1, f) == 1 &&
             fwrite(fs_nodes, sizeof(fs_node_t), (size_t)fs_node_count, f) == (size_t)fs_node_count;
    if (fclose(f) != 0) {
        ok = 0;
    }
    if (!ok) {
        fprintf(stderr, "Error: Failed to write state file %s.\n", filename);
        return -1;
    }
    return 0;
}

// Check that a loaded file system is internally consistent, so that a
// corrupted or hand-crafted state file cannot cause out-of-bounds access.
static int fs_validate(int count, int cwd, fs_node_t *nodes) {
    if (count < 1 || count > MAX_FS_NODES || cwd < 0 || cwd >= count) {
        return -1;
    }
    if (nodes[0].type != FS_DIR || nodes[0].parent != -1) {
        return -1;
    }
    for (int i = 0; i < count; i++) {
        fs_node_t *n = &nodes[i];
        n->name[NAME_SIZE - 1] = '\0';
        n->content[FILE_CONTENT_SIZE - 1] = '\0';
        if (n->type != FS_DIR && n->type != FS_FILE) return -1;
        if (i > 0 && (n->parent < 0 || n->parent >= count || n->parent == i)) return -1;
        if (n->num_children < 0 || n->num_children > MAX_CHILDREN) return -1;
        if (n->type == FS_FILE && n->num_children != 0) return -1;
        for (int c = 0; c < n->num_children; c++) {
            if (n->children[c] <= 0 || n->children[c] >= count) return -1;
        }
    }
    // Every node's parent chain must reach the root (no cycles).
    for (int i = 0; i < count; i++) {
        int p = i, steps = 0;
        while (p != 0) {
            if (nodes[p].type != FS_DIR && p != i) return -1;
            p = nodes[p].parent;
            if (++steps > count) return -1;
        }
    }
    if (nodes[cwd].type != FS_DIR) return -1;
    return 0;
}

// Load the OS state from a file with our custom format.
int load_state(const char *filename) {
    // Static: fs_node_t is ~1 KiB, so the whole table is too big for the stack.
    static fs_node_t loaded[MAX_FS_NODES];
    FILE *f = fopen(filename, "rb");
    if (!f) {
        perror("fopen for load_state");
        return -1;
    }
    char header[8] = {0};
    if (fread(header, sizeof(char), 7, f) != 7 || strcmp(header, "OSSTATE") != 0) {
        fprintf(stderr, "Invalid state file header.\n");
        fclose(f);
        return -1;
    }
    int version;
    if (fread(&version, sizeof(int), 1, f) != 1 || version != 1) {
        fprintf(stderr, "Unsupported state version.\n");
        fclose(f);
        return -1;
    }
    int count, cwd;
    if (fread(&count, sizeof(int), 1, f) != 1 ||
        fread(&cwd, sizeof(int), 1, f) != 1 ||
        count < 1 || count > MAX_FS_NODES ||
        fread(loaded, sizeof(fs_node_t), (size_t)count, f) != (size_t)count ||
        fs_validate(count, cwd, loaded) != 0) {
        fprintf(stderr, "Corrupt or truncated state file.\n");
        fclose(f);
        return -1;
    }
    fclose(f);
    memcpy(fs_nodes, loaded, sizeof(fs_node_t) * (size_t)count);
    fs_node_count = count;
    current_dir = cwd;
    os_state_initialized = 1;
    return 0;
}

// Find a child node by name in the directory at index 'dir_index'.
static int fs_find_child(int dir_index, const char *name) {
    for (int i = 0; i < fs_nodes[dir_index].num_children; i++) {
        int child_index = fs_nodes[dir_index].children[i];
        if (child_index != -1 && strcmp(fs_nodes[child_index].name, name) == 0) {
            return child_index;
        }
    }
    return -1;
}

// Add a new node (file or directory) under parent_index.
static int fs_add_node(int parent_index, const char *name, fs_type_t type) {
    if (fs_node_count >= MAX_FS_NODES) {
        printf("Error: Maximum file system nodes reached.\n");
        return -1;
    }
    if (fs_find_child(parent_index, name) != -1) {
        printf("Error: A file or directory with that name already exists.\n");
        return -1;
    }
    if (fs_nodes[parent_index].num_children >= MAX_CHILDREN) {
        printf("Error: Maximum children reached in this directory.\n");
        return -1;
    }
    int new_index = fs_node_count;
    snprintf(fs_nodes[new_index].name, NAME_SIZE, "%s", name);
    fs_nodes[new_index].type = type;
    fs_nodes[new_index].parent = parent_index;
    fs_nodes[new_index].num_children = 0;
    for (int i = 0; i < MAX_CHILDREN; i++) {
        fs_nodes[new_index].children[i] = -1;
    }
    if (type == FS_FILE) {
        fs_nodes[new_index].content[0] = '\0';
    }
    fs_nodes[parent_index].children[fs_nodes[parent_index].num_children++] = new_index;
    fs_node_count++;
    return 0;
}

// Remove a node by name from parent_index.
static int fs_remove_node(int parent_index, const char *name, fs_type_t expected_type) {
    int child_index = fs_find_child(parent_index, name);
    if (child_index == -1) {
        printf("Error: No such file or directory: %s\n", name);
        return -1;
    }
    if (fs_nodes[child_index].type != expected_type) {
        printf("Error: Type mismatch for %s.\n", name);
        return -1;
    }
    if (expected_type == FS_DIR && fs_nodes[child_index].num_children > 0) {
        printf("Error: Directory not empty: %s\n", name);
        return -1;
    }
    int pos = -1;
    for (int i = 0; i < fs_nodes[parent_index].num_children; i++) {
        if (fs_nodes[parent_index].children[i] == child_index) {
            pos = i;
            break;
        }
    }
    if (pos == -1) return -1;
    for (int i = pos; i < fs_nodes[parent_index].num_children - 1; i++) {
        fs_nodes[parent_index].children[i] = fs_nodes[parent_index].children[i+1];
    }
    fs_nodes[parent_index].num_children--;
    printf("%s removed successfully.\n", name);
    return 0;
}

// Copy a file from source to destination in the same directory.
static int fs_copy_file(int parent_index, const char *src_name, const char *dest_name) {
    int src_index = fs_find_child(parent_index, src_name);
    if (src_index == -1 || fs_nodes[src_index].type != FS_FILE) {
        printf("Error: Source file does not exist: %s\n", src_name);
        return -1;
    }
    if (fs_find_child(parent_index, dest_name) != -1) {
        printf("Error: Destination file already exists: %s\n", dest_name);
        return -1;
    }
    if (fs_add_node(parent_index, dest_name, FS_FILE) != 0) {
        return -1;
    }
    int dest_index = fs_find_child(parent_index, dest_name);
    memcpy(fs_nodes[dest_index].content, fs_nodes[src_index].content, FILE_CONTENT_SIZE);
    printf("Copied %s to %s successfully.\n", src_name, dest_name);
    return 0;
}

// List contents of the directory at index 'dir_index'.
static void fs_list(int dir_index) {
    printf("Contents of %s:\n", fs_nodes[dir_index].name);
    for (int i = 0; i < fs_nodes[dir_index].num_children; i++) {
        int child_index = fs_nodes[dir_index].children[i];
        printf("  %s\t%s\n", fs_nodes[child_index].type == FS_DIR ? "DIR " : "FILE", fs_nodes[child_index].name);
    }
}

// Recursively print the working directory.
static void fs_print_pwd(int dir_index) {
    if (fs_nodes[dir_index].parent == -1) {
        printf("/");
        return;
    }
    fs_print_pwd(fs_nodes[dir_index].parent);
    if (strcmp(fs_nodes[dir_index].name, "/") != 0)
        printf("%s/", fs_nodes[dir_index].name);
}

// Simple text editor: user types lines ending with a single '.'.
static void fs_edit_file(int file_index) {
    char buffer[INPUT_SIZE];
    char new_content[FILE_CONTENT_SIZE] = "";
    printf("Editing file: %s\n", fs_nodes[file_index].name);
    printf("Enter text (end with a single '.' on a new line):\n");
    while (1) {
        if (!fgets(buffer, INPUT_SIZE, stdin)) break;
        buffer[strcspn(buffer, "\n")] = '\0';
        if (strcmp(buffer, ".") == 0) {
            break;
        }
        if (strlen(new_content) + strlen(buffer) + 2 < FILE_CONTENT_SIZE) {
            strcat(new_content, buffer);
            strcat(new_content, "\n");
        } else {
            printf("Warning: File content limit reached.\n");
            break;
        }
    }
    memcpy(fs_nodes[file_index].content, new_content, FILE_CONTENT_SIZE);
    printf("File saved.\n");
}

// ----- Command History (up to 16 commands) -----
#define MAX_HISTORY 16
static char history[MAX_HISTORY][INPUT_SIZE];
static int history_count = 0;

static void add_history(const char *cmd) {
    if (strlen(cmd) == 0) return;
    snprintf(history[history_count % MAX_HISTORY], INPUT_SIZE, "%s", cmd);
    history_count++;
}

static void print_history(void) {
    int start = history_count > MAX_HISTORY ? history_count - MAX_HISTORY : 0;
    for (int i = start; i < history_count; i++) {
        printf("%d: %s\n", i + 1, history[i % MAX_HISTORY]);
    }
}

// ----- The Nested OS Shell -----
void run_os(void) {
    char input[INPUT_SIZE];

    // If a reload path was provided via command-line, load state now.
    if (strlen(reload_path) > 0) {
        if (load_state(reload_path) == 0) {
            printf("OS state reloaded from %s\n", reload_path);
        } else {
            printf("Failed to load state from %s, initializing fresh state.\n", reload_path);
            fs_init();
        }
        reload_path[0] = '\0'; // Clear reload path.
    } else if (!os_state_initialized) {
        fs_init();
    }

    printf("Entering Nested OS Shell. Type 'exit' to return to VM.\n");

    while (!vm_stop_requested) {
        // Check for Control-L (form feed) input to clear screen.
        printf("shell:");
        fs_print_pwd(current_dir);
        printf("> ");
        if (!fgets(input, INPUT_SIZE, stdin))
            break;
        input[strcspn(input, "\n")] = '\0';

        // If the user pressed Ctrl-L (ASCII 12), clear screen.
        if (strcmp(input, "\f") == 0) {
            printf("\033[H\033[J");  // ANSI escape code to clear screen.
            continue;
        }

        // Simulate up-arrow by typing "up".
        if (strcmp(input, "up") == 0 && history_count > 0) {
            snprintf(input, INPUT_SIZE, "%s", history[(history_count - 1) % MAX_HISTORY]);
            printf("%s\n", input);
        }
        add_history(input);

        // Tokenize input.
        char *cmd = strtok(input, " ");
        if (!cmd) continue;

        if (strcmp(cmd, "exit") == 0) {
            break;
        } else if (strcmp(cmd, "help") == 0) {
            printf("Available commands:\n");
            printf("  help             - Show this help message.\n");
            printf("  exit             - Exit the nested OS shell.\n");
            printf("  ls               - List directory contents.\n");
            printf("  mkdir <name>     - Create a new directory.\n");
            printf("  rmdir <name>     - Remove an empty directory.\n");
            printf("  touch <name>     - Create a new file.\n");
            printf("  rm <name>        - Remove a file.\n");
            printf("  cp <src> <dest>  - Copy a file.\n");
            printf("  edit <name>      - Edit a file using the built-in text editor.\n");
            printf("  cat <name>       - Display file contents.\n");
            printf("  cd <name>        - Change directory (.. for parent, / for root).\n");
            printf("  pwd              - Print working directory.\n");
            printf("  history          - Show command history.\n");
            printf("  echo <text>      - Print text.\n");
            printf("  save [filename]  - Save OS state (default: states/save.osstate).\n");
        } else if (strcmp(cmd, "ls") == 0) {
            fs_list(current_dir);
        } else if (strcmp(cmd, "mkdir") == 0) {
            char *name = strtok(NULL, " ");
            if (!name) {
                printf("Usage: mkdir <directory_name>\n");
            } else {
                fs_add_node(current_dir, name, FS_DIR);
            }
        } else if (strcmp(cmd, "rmdir") == 0) {
            char *name = strtok(NULL, " ");
            if (!name) {
                printf("Usage: rmdir <directory_name>\n");
            } else {
                fs_remove_node(current_dir, name, FS_DIR);
            }
        } else if (strcmp(cmd, "touch") == 0) {
            char *name = strtok(NULL, " ");
            if (!name) {
                printf("Usage: touch <file_name>\n");
            } else {
                fs_add_node(current_dir, name, FS_FILE);
            }
        } else if (strcmp(cmd, "rm") == 0) {
            char *name = strtok(NULL, " ");
            if (!name) {
                printf("Usage: rm <file_name>\n");
            } else {
                fs_remove_node(current_dir, name, FS_FILE);
            }
        } else if (strcmp(cmd, "cp") == 0) {
            char *src = strtok(NULL, " ");
            char *dest = strtok(NULL, " ");
            if (!src || !dest) {
                printf("Usage: cp <source_file> <destination_file>\n");
            } else {
                fs_copy_file(current_dir, src, dest);
            }
        } else if (strcmp(cmd, "edit") == 0) {
            char *name = strtok(NULL, " ");
            if (!name) {
                printf("Usage: edit <file_name>\n");
            } else {
                int file_index = fs_find_child(current_dir, name);
                if (file_index == -1) {
                    if (fs_add_node(current_dir, name, FS_FILE) != 0)
                        continue;
                    file_index = fs_find_child(current_dir, name);
                }
                if (fs_nodes[file_index].type != FS_FILE) {
                    printf("Error: Not a file: %s\n", name);
                } else {
                    fs_edit_file(file_index);
                }
            }
        } else if (strcmp(cmd, "cat") == 0) {
            char *name = strtok(NULL, " ");
            if (!name) {
                printf("Usage: cat <file_name>\n");
            } else {
                int child_index = fs_find_child(current_dir, name);
                if (child_index == -1 || fs_nodes[child_index].type != FS_FILE) {
                    printf("Error: No such file: %s\n", name);
                } else {
                    printf("Contents of %s:\n", name);
                    if (strlen(fs_nodes[child_index].content) > 0)
                        printf("%s", fs_nodes[child_index].content);
                    else
                        printf("[Empty file]\n");
                }
            }
        } else if (strcmp(cmd, "cd") == 0) {
            char *name = strtok(NULL, " ");
            if (!name) {
                printf("Usage: cd <directory_name>\n");
            } else if (strcmp(name, "..") == 0) {
                if (fs_nodes[current_dir].parent != -1) {
                    current_dir = fs_nodes[current_dir].parent;
                }
            } else if (strcmp(name, "/") == 0) {
                current_dir = 0;
            } else {
                int child_index = fs_find_child(current_dir, name);
                if (child_index == -1 || fs_nodes[child_index].type != FS_DIR) {
                    printf("Error: No such directory: %s\n", name);
                } else {
                    current_dir = child_index;
                }
            }
        } else if (strcmp(cmd, "pwd") == 0) {
            fs_print_pwd(current_dir);
            printf("\n");
        } else if (strcmp(cmd, "history") == 0) {
            print_history();
        } else if (strcmp(cmd, "echo") == 0) {
            char *text = strtok(NULL, "\n");
            if (text) {
                printf("%s\n", text);
            }
        } else if (strcmp(cmd, "save") == 0) {
            char *fname = strtok(NULL, " ");
            const char *filename = fname ? fname : "states/save.osstate";
            if (save_state(filename) == 0) {
                printf("State saved to %s\n", filename);
            }
        } else {
            printf("Unknown command. Type 'help' for available commands.\n");
        }
    }
    printf("Exiting Nested OS Shell.\n");
}

