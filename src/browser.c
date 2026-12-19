#define _GNU_SOURCE
#include "browser.h"
#include "output.h"
#include "editor.h"
#include <errno.h>
#include <locale.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#ifdef HAVE_CURSES
#include <curses.h>

struct result {
    char *database;
    char *path;
    char *snippet;
    char *summary;
    char location[64];
    long long line;
    int page;
    off_t offset;
};

static struct result *results;
static int count, capacity;

void add_result(FILE *output, const char *database, const char *path,
                long long line, int page, const char *location, const char *snippet)
{
    if (count == capacity) {
        capacity = capacity ? capacity * 2 : 32;
        results = realloc(results, capacity * sizeof *results);
        if (!results)
            exit(1);
    }
    struct result *result = &results[count++];
    result->database = strdup(database);
    result->path = strdup(path);
    result->snippet = strdup(snippet);
    if (!result->database || !result->path || !result->snippet)
        exit(1);
    snprintf(result->location, sizeof result->location, "%s", location);
    result->line = line;
    result->page = page;
    result->offset = ftello(output);
    result->summary = strdup(snippet);
    if (!result->summary)
        exit(1);
    char *out = result->summary;
    for (const unsigned char *p = (const unsigned char *)snippet; *p; p++) {
        if (*p == 1 || *p == 2)
            *out++ = *p == 1 ? '[' : ']';
        else if (*p > 32 && *p != 127)
            *out++ = *p;
        else if (out != result->summary && out[-1] != ' ')
            *out++ = ' ';
    }
    *out = 0;
    for (char *p = result->snippet; *p; p++)
        if (*p != 1 && *p != 2 && ((unsigned char)*p < 32 || *p == 127))
            *p = ' ';
}

static const char *filename(const char *path)
{
    const char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}

static void open_selected(const struct result *result, const char *editor)
{
    endwin();
    pid_t child = fork();
    if (!child) {
        if (access(result->path, R_OK)) {
            perror(result->path);
            _exit(1);
        }
        open_editor(editor, result->path, result->line, result->page);
        _exit(1);
    }

    int status = 0;
    pid_t done = -1;
    if (child < 0)
        perror("flocate: fork");
    else {
        do {
            done = waitpid(child, &status, 0);
        } while (done < 0 && errno == EINTR);
    }
    if (done < 0 || !WIFEXITED(status) || WEXITSTATUS(status)) {
        fputs("Press Enter to return to results.", stderr);
        while (getchar() != '\n' && !feof(stdin) && !ferror(stdin)) {}
    }
    clearok(stdscr, TRUE);
}

static int preview(FILE *output, const struct result *result, int row, int skip)
{
    if (fseeko(output, result->offset, SEEK_SET))
        return 0;
    char *text = NULL;
    size_t size = 0;
    int more = 0;
    while (getline(&text, &size, output) > 0) {
        if (!strncmp(text, "\033[0m", 4) || *text == '\n')
            break;
        if (row >= LINES - 1) {
            more = 1;
            break;
        }
        if (skip) {
            skip--;
            continue;
        }
        text[strcspn(text, "\n")] = 0;
        if (text[2] == '>')
            attron(A_BOLD | COLOR_PAIR(2));
        mvaddnstr(row++, 1, text, COLS - 2);
        attrset(A_NORMAL);
    }
    free(text);
    return more;
}

static void excerpt(const char *snippet, int row)
{
    move(row, 1);
    while (*snippet && getcury(stdscr) < LINES - 2) {
        size_t length = strcspn(snippet, "\1\2");
        int room = (LINES - 2 - getcury(stdscr)) * COLS - getcurx(stdscr);
        if (length > (size_t)room)
            length = room;
        if (length)
            addnstr(snippet, length);
        snippet += length;
        if (*snippet == 1)
            attron(A_BOLD | COLOR_PAIR(2));
        else if (*snippet == 2)
            attrset(A_NORMAL);
        else
            break;
        snippet++;
    }
    attrset(A_NORMAL);
}

static int find_next(int selected, const char *needle)
{
    for (int step = 1; step <= count; step++) {
        int index = (selected + step) % count;
        if (strcasestr(results[index].summary, needle) || strcasestr(results[index].path, needle))
            return index;
    }
    return selected;
}

static void clear_results(void)
{
    for (int i = 0; i < count; i++) {
        free(results[i].path);
        free(results[i].database);
        free(results[i].snippet);
        free(results[i].summary);
    }
    free(results);
    results = NULL;
    count = capacity = 0;
}

int browse_results(FILE *output, const char *editor, int context,
                   reload_fn reload, const char *query, int grouped)
{
    int live = reload && !query;
    if (!count && !live) {
        puts("No matches.");
        return 1;
    }
    setlocale(LC_CTYPE, "");
    SCREEN *screen = newterm(NULL, stdout, stdin);
    if (!screen)
        return 0;
    cbreak();
    noecho();
    keypad(stdscr, TRUE);
    curs_set(0);
    set_escdelay(40);
    define_key("\033[A", KEY_UP);
    define_key("\033[B", KEY_DOWN);
    if (has_colors()) {
        start_color();
        use_default_colors();
        init_pair(1, COLOR_CYAN, -1);
        init_pair(2, COLOR_YELLOW, -1);
    }

    int selected = 0, top = 0, skip = 0;
    char needle[128] = "", input[256] = "";
    int editing = live, refresh_query = 0, parent = 0;
    char *expanded = NULL;
    for (;;) {
        if (refresh_query) {
            clear_results();
            rewind(output);
            truncated = 0;
            reload(output, live ? input : query, expanded);
            if (selected >= count)
                selected = 0;
            top = skip = refresh_query = 0;
        }
        erase();
        if (LINES < 8 || COLS < 30) {
            addnstr("Resize or q to quit", COLS - 1);
            if (getch() == 'q')
                break;
            continue;
        }
        int rows = context >= 0 ? (LINES - 4) / 2 : LINES - 7;
        if (rows > count)
            rows = count;
        if (top > selected)
            top = selected;
        if (top + rows <= selected)
            top = selected - rows + 1;
        if (top + rows > count)
            top = count - rows;

        struct result *current = count ? &results[selected] : NULL;
        attron(A_BOLD | COLOR_PAIR(1));
        mvprintw(0, 1, "flocate  %d/%d%s", count ? selected + 1 : 0, count, truncated ? "+" : "");
        int start = getcurx(stdscr) + 3;
        if (live && start < COLS - 2) {
            mvaddstr(0, start, editing ? "> " : "  ");
            addnstr(input, COLS - start - 2);
        } else if (current && start < COLS - 1)
            mvaddnstr(0, start, filename(current->database), COLS - start - 1);
        attrset(A_NORMAL);
        for (int i = 0; i < rows; i++) {
            struct result *item = &results[top + i];
            if (top + i == selected)
                attron(A_REVERSE | A_BOLD);
            move(i + 1, 0);
            hline(' ', COLS);
            printw("%c%3d  ", top + i == selected ? '>' : ' ', top + i + 1);
            int width = COLS / 3;
            addnstr(filename(item->path), width - 1);
            mvaddnstr(i + 1, width + 6, item->location, COLS - width - 7);
            int column = width + 8 + strlen(item->location);
            if (column < COLS - 1)
                mvaddnstr(i + 1, column, item->summary, COLS - column - 1);
            attrset(A_NORMAL);
        }
        attron(COLOR_PAIR(1));
        const char *message = *input ? "No matches" : "Type to search";
        mvaddnstr(rows + 2, 1, current ? current->path : message, COLS - 2);
        attrset(A_NORMAL);
        int more = 0;
        if (current && context >= 0)
            more = preview(output, current, rows + 3, skip);
        else if (current)
            excerpt(current->snippet, rows + 3);
        attron(A_REVERSE);
        mvaddnstr(LINES - 1, 0, expanded ? " Enter open  Backspace groups  Esc quit " :
                  grouped ? " Enter expand  Up/Down move  Esc quit " :
                  editing ? " Type to search  Up/Down move  Enter open  Tab navigate  Esc quit " :
                  context >= 0 ?
                  " Up/Down move  Enter open  h/l context  / find  q quit " :
                  " Up/Down move  Enter open  Space/b page  / find  q quit ", COLS - 1);
        attrset(A_NORMAL);
        int key = getch();
        int previous = selected;
        if ((!editing && key == 'q') || key == 27 || key == ERR)
            break;
        if (live && !expanded && key == '\t') {
            editing = !editing;
            continue;
        }
        int back = key == KEY_BACKSPACE || key == 127 || key == 8;
        if (expanded && back) {
            free(expanded);
            expanded = NULL;
            selected = parent;
            editing = live;
            refresh_query = 1;
            continue;
        }
        if (editing && (back || key == 21 || (key >= 32 && key <= 255))) {
            size_t length = strlen(input);
            if (key == 21)
                input[0] = 0;
            else if (back && length) {
                do { length--; } while (length && (input[length] & 0xc0) == 0x80);
                input[length] = 0;
            } else if (!back && length < sizeof input - 1) {
                input[length] = key;
                input[length + 1] = 0;
            }
            selected = 0;
            refresh_query = 1;
            continue;
        }
        if (!current)
            continue;
        switch (key) {
        case KEY_UP: case 'k': selected--; break;
        case KEY_DOWN: case 'j': selected++; break;
        case KEY_NPAGE: case ' ': selected += rows; break;
        case KEY_PPAGE: case 'b': selected -= rows; break;
        case KEY_HOME: case 'g': selected = 0; break;
        case KEY_END: case 'G': selected = count - 1; break;
        case 'h': if (skip) skip--; break;
        case 'l': if (more) skip++; break;
        case '/':
            move(LINES - 1, 0);
            clrtoeol();
            addch('/');
            echo();
            curs_set(1);
            getnstr(needle, sizeof needle - 1);
            noecho();
            curs_set(0);
            selected = find_next(selected, needle);
            break;
        case 'n': if (*needle) selected = find_next(selected, needle); break;
        case KEY_ENTER: case '\r': case '\n':
            if (grouped && !expanded) {
                expanded = strdup(current->path);
                parent = selected;
                selected = editing = 0;
                refresh_query = 1;
            } else
                open_selected(current, editor);
            break;
        }
        if (selected < 0)
            selected = 0;
        if (selected >= count)
            selected = count - 1;
        if (previous != selected)
            skip = 0;
    }
    free(expanded);
    endwin();
    delscreen(screen);
    clear_results();
    return 1;
}
#else
void add_result(FILE *output, const char *database, const char *path,
                long long line, int page, const char *location, const char *snippet)
{
    (void)output; (void)database; (void)path; (void)line;
    (void)page; (void)location; (void)snippet;
}

int browse_results(FILE *output, const char *editor, int context,
                   reload_fn reload, const char *query, int grouped)
{
    (void)output; (void)editor; (void)context; (void)reload; (void)query; (void)grouped;
    return 0;
}
#endif
