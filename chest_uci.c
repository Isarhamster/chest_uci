/*
 * chest_uci -  For Copyright information read file "readme.md".
 *
 * (C) Jens Nissen 2025
 */
 
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define LINE_SIZE 1024
#define CMD_FILE  "chest_input.txt"
#define OUT_FILE  "chest_output.txt"

#define VERSION "CHEST_UCI 1.0"
#define COPYRIGHT "(C) Jens Nissen 2025"
#define DCHEST "./dchest"

#define START_FEN "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"

/* path to chest executable */
char dchest[260] = DCHEST;

static char current_fen[LINE_SIZE] = {0};
static char job_type[32] = "o";
static char depth[32] = {0};

void chomp(char *s) {
    s[strcspn(s, "\r\n")] = 0;
}

/* write FEN as EPD */
void write_chest_input(const char *fen)
{
    FILE *f = fopen(CMD_FILE, "w");
    if (!f) return;

    char board[128], side;

    sscanf(fen, "%127[^ ] %c", board, &side);

    fprintf(f, "LE\n");
    fprintf(f, "j%s\n", job_type);
    fprintf(f, "F %s\n", current_fen);
    fprintf(f, "z%s%c\n", depth, side);
    fprintf(f, "..\n");

    fclose(f);
}

/* run chest and capture output */
void run_chest(void) {
    char cmd[LINE_SIZE];
    snprintf(cmd, sizeof(cmd), "%s %s < /dev/null > %s", dchest, CMD_FILE, OUT_FILE);
    if (system(cmd) != 0) {
        fprintf(stderr, "Warning: failed to run chest command\n");
    }
}

int parse_mate_length(const char *line)
{
    int n;
    if (sscanf(line, "Solution (in %d moves):", &n) == 1)
        return n;
    return -1;
}

int check_no_solution(const char *line)
{
    if (line == strstr(line, "No Solution"))
        return 1;
    return 0;
}

/* --- Bug 4 fix: rewrite parse_chest_move ---
 *
 * Convert a single chest move token to UCI coordinate notation.
 * Returns length of UCI string, or 0 if parse fails.
 *
 * Chest move formats:
 *   Normal:    "e2e4", "Ra1-a8", "Rf6:f7" (capture via colon)
 *   Capture:   "Qxg6" (x between source and dest)
 *   Pawn cap:  "fxg6" (file + x + dest)
 *   Castling:  "O-O" (kingside), "O-O-O" (queenside)
 *   Promotion: "e8=Q"
 *   Check:     trailing '+' (ignored, stripped)
 *
 * UCI output:
 *   "e2e4", "a1a8", "f6g6", "e7e8q", "e1g1", "e1c1"
 */
/*
 * Convert a chest move line to UCI coordinate notation.
 *
 * Chest formats moves with spaces and separators:
 *   "Ra1 - a8"     -> a1a8
 *   "Rf6 : f7"     -> f6f7   (colon = capture)
 *   "Qxg6+"        -> ???    (x-capture, no source square)
 *   "fxg6"         -> ???    (pawn capture, file only)
 *   "O-O"          -> e1g1   (kingside castle)
 *   "O-O-O"        -> e1c1   (queenside castle)
 *   "e8=Q"         -> ???e8q (promotion)
 *
 * Strategy: strip ALL whitespace, separators (- and :), and check
 * suffixes (+, #) from the entire line first, then parse the
 * resulting compact token.
 */
int parse_chest_move(const char *line, char *uci)
{
    char buf[128];
    int blen = 0;

    /* Step 1: Copy entire line, removing whitespace, '-', ':', '+', '#'
     * but keeping alnum, 'x', '=', and 'O' */
    while (*line && blen < (int)sizeof(buf) - 1) {
        char c = *line++;
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n')
            continue;
        if (c == '-' || c == ':' || c == '+' || c == '#')
            continue;
        buf[blen++] = c;
    }
    buf[blen] = '\0';

    if (blen == 0) {
        *uci = '\0';
        return 0;
    }

    /* Step 2: Handle castling — starts with 'O' or '0' */
    if (buf[0] == 'O' || buf[0] == '0') {
        int ocount = 0;
        for (int i = 0; i < blen; i++) {
            if (buf[i] == 'O' || buf[i] == '0')
                ocount++;
        }
        if (ocount == 2) {
            strcpy(uci, "e1g1");
            return 4;
        } else if (ocount == 3) {
            strcpy(uci, "e1c1");
            return 4;
        }
    }

    /* Step 3: Strip leading piece letter (uppercase, not a file) */
    int start = 0;
    if (isupper((unsigned char)buf[0]) && buf[0] != 'O') {
        /* Check it's a piece letter, not a file (files are lowercase) */
        start = 1;
    }

    /* Step 4: Extract remaining token */
    char tok[64];
    int tlen = 0;
    for (int i = start; i < blen; i++)
        tok[tlen++] = buf[i];
    tok[tlen] = '\0';

    /* Step 5: Handle promotion */
    char promo = '\0';
    char *eq = strchr(tok, '=');
    if (eq && eq[1]) {
        promo = tolower((unsigned char)eq[1]);
        *eq = '\0';
        tlen = strlen(tok);
    }

    /* Step 6: Remove 'x' (capture notation) */
    char clean[64];
    int clen = 0;
    for (int i = 0; i < tlen; i++) {
        if (tok[i] == 'x' || tok[i] == 'X')
            continue;
        clean[clen++] = tok[i];
    }
    clean[clen] = '\0';

    /* Step 7: Output based on length */
    if (clen >= 4) {
        /* Full move: source(2) + dest(2) — take first 4 chars */
        uci[0] = clean[0];
        uci[1] = clean[1];
        uci[2] = clean[clen - 2];
        uci[3] = clean[clen - 1];
        if (promo) {
            uci[4] = promo;
            uci[5] = '\0';
            return 5;
        }
        uci[4] = '\0';
        return 4;
    } else if (clen == 3 && promo) {
        /* e.g. "exd8=Q" -> file + dest, output dest + promo */
        uci[0] = clean[1];
        uci[1] = clean[2];
        uci[2] = promo;
        uci[3] = '\0';
        return 3;
    } else if (clen == 2) {
        /* Just destination — best effort */
        uci[0] = clean[0];
        uci[1] = clean[1];
        if (promo) {
            uci[2] = promo;
            uci[3] = '\0';
            return 3;
        }
        uci[2] = '\0';
        return 2;
    }

    /* Fallback */
    snprintf(uci, 8, "%s", clean);
    return strlen(uci);
}

int parse_time_ms(const char *line)
{
    const char *p;
    double sec;

	if (line != strstr(line, "Time")) return -1;

    /* find '=' */
    p = strchr(line, '=');
    if (!p)
        return -1;

    /* scan number after '=' */
    if (sscanf(p + 1, " %lf", &sec) == 1)
    {
        int n = (int)(sec * 1000.0 + 0.5);
        if (n==0) n = 1;
        return n;
	}
    return -1;
}

/* --- Bug 7 fix: read entire file into buffer --- */
/* Returns malloc'd buffer (caller frees) or NULL */

/* --- Bug 1 fix: parse refutation moves when no solution --- */
/* Parse first refutation move from a "refu" line */
int parse_refu_move(const char *line, char *uci)
{
    /* Format: "refu  N: <move> <response> [depth]" */
    const char *colon;

    /* Find the colon after refu number */
    colon = strchr(line, ':');
    if (!colon)
        return 0;
    colon++; /* skip ':' */
    /* Skip spaces */
    while (*colon == ' ')
        colon++;

    /* Now parse the move token */
    return parse_chest_move(colon, uci);
}

/* extract first move from chest output */
void extract_bestmove()
{
    FILE *f = fopen(OUT_FILE, "r");
    char line[LINE_SIZE];

    if (!f) {
        printf("bestmove 0000\n");
        return;
    }

    int mate = -1;
    int time_ms = 0;
    char bestmove[LINE_SIZE] = "";
    char refu_move[LINE_SIZE] = "";
    int n = 1;

    /* Read entire file into memory for robust two-pass parsing (Bug 7 fix) */
    char *lines_buf[4096];
    int num_lines = 0;
    int solution_line_idx = -1;
    int no_solution = 0;

    /* First pass: read all lines, find solution/no-solution marker */
    while (fgets(line, sizeof(line), f)) {
        /* Store a copy */
        lines_buf[num_lines] = strdup(line);
        num_lines++;
        if (num_lines >= 4096) break;
    }
    fclose(f);

    /* Find key markers */
    for (int i = 0; i < num_lines; i++) {
        if (check_no_solution(lines_buf[i])) {
            no_solution = 1;
            break;
        }
        if (mate < 0) {
            mate = parse_mate_length(lines_buf[i]);
            if (mate > 0) {
                solution_line_idx = i + 1; /* moves start on next line */
            }
        }
        int t = parse_time_ms(lines_buf[i]);
        if (t >= 0) {
            time_ms = t;
        }
    }

    if (mate > 0 && solution_line_idx >= 0) {
        /* Second pass: parse solution moves starting from solution_line_idx */
        for (int i = solution_line_idx; i < num_lines; i++) {
            /* Orthodox output: all solution moves are tab-indented.
             * Selfmate/helpmate output: only the key move is tab-indented;
             * solution continuations appear as "solu" lines, and refutations
             * as "refu" lines (neither tab-indented). We skip refu lines,
             * but must continue scanning past them to pick up solu lines. */

            /* Stop at lines that are clearly past the solution section */
            if (strncmp(lines_buf[i], "Refu tab:", 9) == 0)
                break;
            if (parse_time_ms(lines_buf[i]) >= 0)
                break;

            if (lines_buf[i][0] == '\t') {
                /* Tab-indented: this is the key move (first line of solution) */
                if (parse_chest_move(lines_buf[i], bestmove)) {
                    /* For selfmate/helpmate jobs, negate the mate score.
                     * In UCI, "score mate +N" means the side to move
                     * delivers mate in N. But in selfmate, White forces
                     * Black to mate White, so the side to move will be
                     * mated — the score must be negative. Without this,
                     * GUIs like ChessX display selfmate solutions as
                     * direct mates. */
                    int mate_score = mate;
                    if (job_type[0] == 's' || job_type[0] == 'S' ||
                        job_type[0] == 'h' || job_type[0] == 'H') {
                        mate_score = -mate;
                    }
                    printf(
                        "info depth %d nodes 1 time %d score mate %d multipv %d pv %s\n",
                        mate,
                        time_ms,
                        mate_score,
                        n,
                        bestmove
                    );
                    n++;
                }
            } else if (strncmp(lines_buf[i], "solu", 4) == 0) {
                /* "solu" line: forced response from the opponent in
                 * selfmate/helpmate. These represent the actual solution
                 * continuation — the opponent is forced into this move.
                 * We don't report them as separate PV lines (they belong
                 * to the key move's variation), but we keep scanning. */
                continue;
            } else if (strncmp(lines_buf[i], "refu", 4) == 0) {
                /* "refu" line: refutation attempt that fails.
                 * Keep scanning for subsequent solu lines. */
                continue;
            } else {
                /* Unknown line format that isn't tab-indented — stop */
                break;
            }
        }
    } else if (no_solution) {
        /* Bug 1 fix: parse first refutation move */
        for (int i = 0; i < num_lines; i++) {
            if (parse_refu_move(lines_buf[i], refu_move)) {
                strncpy(bestmove, refu_move, sizeof(bestmove) - 1);
                bestmove[sizeof(bestmove) - 1] = '\0';
                break;
            }
        }
    }

    /* Free stored lines */
    for (int i = 0; i < num_lines; i++)
        free(lines_buf[i]);

    /* Bug 1 fix: always emit a bestmove */
    if (bestmove[0])
        printf("bestmove %s\n", bestmove);
    else
        printf("bestmove 0000\n");
}



int main(void) {
    char line[LINE_SIZE];

    setbuf(stdout, NULL);

    while (fgets(line, sizeof(line), stdin)) {
        chomp(line);

        if (!strcmp(line, "uci")) {
        	printf("id name %s\n", VERSION);
            printf("id author %s\n", COPYRIGHT);
            /* Job option */
			printf("option name job type combo default o var o var O var s var S var h var H\n");
			printf("option name backend type string default \"%s\"\n", DCHEST);
            printf("uciok\n");
        }
        else if (!strcmp(line, "isready")) {
            printf("readyok\n");
        }
        /* Bug 3 fix: handle position startpos */
        else if (!strncmp(line, "position startpos", 17)) {
            strcpy(current_fen, START_FEN);
        }
        else if (!strncmp(line, "position fen ", 13)) {
            strcpy(current_fen, line + 13);
        }
        /*
         * Setoption handler — accept BOTH formats:
         *   Full UCI:  "setoption name job value s"
         *   Short:     "setoption job s"
         *   Full UCI:  "setoption name backend value ./dchest"
         *   Short:     "setoption backend ./dchest"
         */
    	else if (!strncmp(line, "setoption", 9)) {
            const char *p = line + 9;
            /* skip whitespace */
            while (*p == ' ') p++;

            /* optional "name " keyword */
            if (!strncmp(p, "name ", 5))
                p += 5;
            while (*p == ' ') p++;

            if (!strncmp(p, "job", 3) && (p[3] == ' ' || p[3] == '\0')) {
                p += 3;
                while (*p == ' ') p++;
                /* optional "value " keyword */
                if (!strncmp(p, "value ", 6))
                    p += 6;
                while (*p == ' ') p++;
                strncpy(job_type, p, sizeof(job_type) - 1);
                job_type[sizeof(job_type) - 1] = '\0';
            }
            else if (!strncmp(p, "backend", 7) && (p[7] == ' ' || p[7] == '\0')) {
                p += 7;
                while (*p == ' ') p++;
                /* optional "value " keyword */
                if (!strncmp(p, "value ", 6))
                    p += 6;
                while (*p == ' ') p++;
                strncpy(dchest, p, sizeof(dchest) - 1);
                dchest[sizeof(dchest) - 1] = '\0';
                /* Strip surrounding quotes if present */
                {
                    size_t dl = strlen(dchest);
                    if (dl > 0 && dchest[dl - 1] == '"')
                        dchest[dl - 1] = '\0';
                    if (dl > 1 && dchest[0] == '"')
                        memmove(dchest, dchest + 1, dl);
                }
            }
            /* Unknown setoption targets are silently ignored */
    	}
        /* Bug 5 fix: handle "go" with or without depth */
        else if (line == strstr(line, "go")) {
            const char *dp = strstr(line, "depth ");
            if (dp) {
                strncpy(depth, dp + 6, sizeof(depth) - 1);
                depth[sizeof(depth) - 1] = '\0';
            } else {
                /* No depth specified — default to a reasonable search */
                strcpy(depth, "3");
            }

            write_chest_input(current_fen);
            run_chest();

            extract_bestmove();
        }
        else if (!strcmp(line, "quit")) {
            break;
        }
    }
    return 0;
}
