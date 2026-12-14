/* Lessons from the C solvers, as text (tools/check_solve.py's): reads its "# PUZZLE SCRAMBLE" lines, prints each lesson. */
#include <stdio.h>
#include <string.h>
#include "big.h"
#include "small.h"
#include "methods.h"

static void print_lesson(const Stages *ss)
{
    for (int i = 0; i < ss->n; i++) {
        const Stage *st = &ss->st[i];
        printf("== %s | %s | %s\n", st->key, st->title, st->body);
        for (int j = 0; j < st->np; j++) {
            char m[2048]; seq_join(st->parts[j].moves, m, sizeof m);
            char f[FOCUS_LEN]; int n = 0;                  /* (a Megaminx's focus is its colours' names, with commas) */
            for (const char *q = st->parts[j].focus; *q; q++) if (*q != ',') f[n++] = *q;
            f[n] = 0;
            printf("-- %s | %s | %s\n", st->parts[j].caption, m, f);
        }
    }
}

int main(void)
{
    static char line[8192];
    while (fgets(line, sizeof line, stdin)) {
        if (line[0] != '#') continue;
        line[strcspn(line, "\n")] = 0;
        char p[8]; int off = 0; sscanf(line + 2, "%7s%n", p, &off);
        const char *scr = line + 2 + off;
        printf("%s\n", line);
        Stages ss = { 0 }; bool ok = false;
        Cube c;
        if (!strcmp(p, "3") || !strcmp(p, "2")) { cube_init(&c, p[0] - '0'); if (p[0] == '2') strcpy(c.ref, "UFR"); cube_apply(&c, scr); ok = p[0] == '3' ? solve3(&c, &ss) : solve2(&c, &ss); }
        else if (!strcmp(p, "4") || !strcmp(p, "5")) { cube_init(&c, p[0] - '0'); if (p[0] == '4') strcpy(c.ref, "UFR"); cube_apply(&c, scr); ok = p[0] == '4' ? solve4(&c, &ss) : solve5(&c, &ss); }
        else if (!strcmp(p, "P") || !strcmp(p, "S")) {
            Twisty t; bool ok2;
            if (p[0] == 'P') { pyr_init(&t); ok2 = pyr_apply(&t, scr); } else { skb_init(&t); ok2 = skb_apply(&t, scr); }
            ok = ok2 && (p[0] == 'P' ? solve_pyraminx(&t, &ss) : solve_skewb(&t, &ss));
        }
        else if (!strcmp(p, "3C") || !strcmp(p, "3R") || !strcmp(p, "2O") || !strcmp(p, "4Y")) {
            cube_init(&c, p[0] - '0'); if (p[0] != '3') strcpy(c.ref, "UFR"); cube_apply(&c, scr);
            ok = p[1] == 'C' ? solve_cfop(&c, &ss) : p[1] == 'R' ? solve_roux(&c, &ss) : p[1] == 'O' ? solve_ortega(&c, &ss) : solve_yau(&c, &ss);
        }
        else if (!strcmp(p, "M")) { Mgx t; mgx_init(&t); ok = mgx_apply(&t, scr) && solve_megaminx(&t, &ss); }
        else if (!strcmp(p, "O")) { Fto t; fto_init(&t); ok = fto_apply(&t, scr) && solve_fto(&t, &ss); }
        else if (!strcmp(p, "Q")) { Sq1 t; sq1_init(&t); ok = sq1_apply(&t, scr) && solve_square1(&t, &ss); }
        else { printf("(no %s yet)\n", p); continue; }
        if (!ok) printf("(failed)\n"); else print_lesson(&ss);
        stages_free(&ss);
    }
    return 0;
}
