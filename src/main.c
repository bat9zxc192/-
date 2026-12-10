#include <stdio.h>
#include "route.h"

#ifdef _WIN32
#include <windows.h>
#endif

#define MENU_EXIT 0

/* Печать строки UTF-8 в поле шириной width символов (не байтов),
 * с обрезкой по границе символа. right = 1 — выравнивание вправо. */
static void print_field(const char *s, int width, int right)
{
    int chars = 0, bytes = 0, i;

    while (s[bytes] != '\0' && chars < width) {
        bytes++;
        while ((s[bytes] & 0xC0) == 0x80)   /* байты продолжения символа */
            bytes++;
        chars++;
    }
    if (right)
        for (i = chars; i < width; i++)
            putchar(' ');
    fwrite(s, 1, (size_t)bytes, stdout);
    if (!right)
        for (i = chars; i < width; i++)
            putchar(' ');
}

static void setup_console(void)
{
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif
}

/* Пропустить остаток введённой строки */
static void discard_line(void)
{
    int c;
    do {
        c = getchar();
    } while (c != '\n' && c != EOF);
}

/* Прочитать пункт меню; при конце ввода — выход, при мусоре — -1 */
static int read_choice(void)
{
    int choice = -1;
    int r = scanf("%d", &choice);

    if (r == EOF) {
        choice = MENU_EXIT;
    } else if (r != 1) {
        discard_line();
        choice = -1;
    }
    return choice;
}

/* Запросить вершину (имя или номер); -1, если не найдена */
static int ask_vertex(const route_graph *g, const char *prompt)
{
    char buf[ROUTE_NAME_LEN];
    int v = -1;

    printf("%s", prompt);
    if (scanf("%63s", buf) == 1) {
        v = route_graph_find(g, buf);
        if (v < 0 && (sscanf(buf, "%d", &v) != 1 || v < 0 || v >= route_graph_vertices(g)))
            v = -1;
        if (v < 0)
            printf("Вершина \"%s\" не найдена.\n", buf);
    }
    return v;
}

/* Запросить пару вершин; 1 — обе введены корректно */
static int ask_pair(const route_graph *g, int *from, int *to)
{
    int ok = 0;

    *from = ask_vertex(g, "Откуда: ");
    if (*from >= 0) {
        *to = ask_vertex(g, "Куда: ");
        ok = (*to >= 0);
    }
    return ok;
}

static void find_and_print(const route_graph *g, int from, int to,
                           route_algorithm alg, const char *title)
{
    route_path p;
    route_status st = route_find(g, from, to, alg, &p);

    print_field(title, 14, 0);
    printf(": ");
    if (st == ROUTE_OK)
        route_path_print(g, &p, stdout);
    else
        printf("ошибка — %s\n", route_strerror(st));
    route_path_free(&p);
}

static void compare_algorithms(const route_graph *g, int from, int to)
{
    find_and_print(g, from, to, ROUTE_ALG_DIJKSTRA, "Дейкстра");
    find_and_print(g, from, to, ROUTE_ALG_BELLMAN_FORD, "Беллман–Форд");
    find_and_print(g, from, to, ROUTE_ALG_FLOYD, "Флойд–Уоршелл");
}

/* Печать всех маршрутов из дерева кратчайших путей */
static void print_tree(const route_graph *g, const route_tree *t)
{
    route_path p;
    int v;

    printf("Кратчайшие маршруты из %s:\n", route_graph_get_name(g, t->source));
    for (v = 0; v < t->n; v++) {
        printf("  до ");
        print_field(route_graph_get_name(g, v), 16, 0);
        if (route_tree_path(t, v, &p) == ROUTE_OK)
            route_path_print(g, &p, stdout);
        else
            printf("недостижима\n");
        route_path_free(&p);
    }
}

static void print_all_from(const route_graph *g, int src)
{
    route_tree t;
    route_status st;

    if (route_graph_has_negative(g))
        st = route_bellman_ford(g, src, &t);
    else
        st = route_dijkstra(g, src, &t);

    if (st == ROUTE_OK) {
        print_tree(g, &t);
        route_tree_free(&t);
    } else {
        printf("Ошибка: %s\n", route_strerror(st));
    }
}

static void print_matrix_table(const route_graph *g, const route_matrix *m)
{
    int i, j;
    double d;

    printf("Матрица стоимостей (Флойд–Уоршелл), '-' — пути нет:\n%12s", "");
    for (j = 0; j < m->n; j++) {
        putchar(' ');
        print_field(route_graph_get_name(g, j), 9, 1);
    }
    printf("\n");
    for (i = 0; i < m->n; i++) {
        print_field(route_graph_get_name(g, i), 12, 0);
        for (j = 0; j < m->n; j++) {
            d = m->dist[i * m->n + j];
            if (d >= ROUTE_INF)
                printf("%10s", "-");
            else
                printf("%10g", d);
        }
        printf("\n");
    }
}

static void print_matrix(const route_graph *g)
{
    route_matrix m;
    route_status st = route_floyd_warshall(g, &m);

    if (st == ROUTE_OK) {
        print_matrix_table(g, &m);
        route_matrix_free(&m);
    } else {
        printf("Ошибка: %s\n", route_strerror(st));
    }
}

static void show_menu(void)
{
    printf("\n==== Выбор маршрута наименьшей стоимости ====\n"
           "1. Показать граф\n"
           "2. Найти маршрут (автовыбор алгоритма)\n"
           "3. Сравнить все алгоритмы для пары вершин\n"
           "4. Маршруты из вершины во все остальные\n"
           "5. Матрица стоимостей между всеми парами\n"
           "0. Выход\n"
           "Ваш выбор: ");
}

/* Выполнить выбранный пункт меню (ветвление вместо switch/break) */
static void execute_choice(const route_graph *g, int choice)
{
    int from, to;

    if (choice == 1) {
        route_graph_print(g, stdout);
    } else if (choice == 2) {
        if (ask_pair(g, &from, &to))
            find_and_print(g, from, to, ROUTE_ALG_AUTO, "Маршрут");
    } else if (choice == 3) {
        if (ask_pair(g, &from, &to))
            compare_algorithms(g, from, to);
    } else if (choice == 4) {
        from = ask_vertex(g, "Начальная вершина: ");
        if (from >= 0)
            print_all_from(g, from);
    } else if (choice == 5) {
        print_matrix(g);
    } else if (choice != MENU_EXIT) {
        printf("Нет такого пункта.\n");
    }
}

static void run_menu(const route_graph *g)
{
    int choice = -1;

    while (choice != MENU_EXIT) {
        show_menu();
        choice = read_choice();
        execute_choice(g, choice);
    }
}

/* Неинтерактивный режим: маршрут между двумя вершинами из командной строки */
static int run_batch(const route_graph *g, const char *from_name, const char *to_name)
{
    int code = 0;
    int from = route_graph_find(g, from_name);
    int to = route_graph_find(g, to_name);

    if (from < 0 || to < 0) {
        fprintf(stderr, "Вершина не найдена.\n");
        code = 1;
    } else {
        compare_algorithms(g, from, to);
    }
    return code;
}

int main(int argc, char **argv)
{
    route_graph *g = NULL;
    route_status st;
    int code = 0;

    setup_console();

    if (argc < 2) {
        fprintf(stderr, "Использование: %s файл_графа [откуда куда]\n", argv[0]);
        code = 1;
    } else {
        st = route_graph_load(argv[1], &g);
        if (st != ROUTE_OK) {
            fprintf(stderr, "Не удалось загрузить граф: %s\n", route_strerror(st));
            code = 1;
        }
    }

    if (code == 0) {
        if (argc >= 4)
            code = run_batch(g, argv[2], argv[3]);
        else
            run_menu(g);
    }

    route_graph_free(g);
    return code;
}
