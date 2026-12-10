/*
 * route.c — реализация библиотеки поиска маршрута наименьшей стоимости.
 *
 * Код написан по принципам структурного программирования:
 *   1) используются только три базовые конструкции — следование,
 *      ветвление (if/else) и цикл с явным условием (while, for);
 *   2) нет операторов goto, break, continue и «бесконечных» циклов;
 *   3) каждая подпрограмма имеет один вход и один выход
 *      (единственный return в конце);
 *   4) задача декомпозирована «сверху вниз»: каждая подпрограмма решает
 *      одну небольшую подзадачу.
 *
 * Типовой приём: переменная st (код состояния) проходит через цепочку
 * шагов вида  if (st == ROUTE_OK) st = следующий_шаг(...);
 * При первой ошибке остальные шаги пропускаются без досрочного выхода.
 */
#include "route.h"

#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ctype.h>
#include <errno.h>

typedef struct {
    int    to;     /* конечная вершина ребра */
    double cost;   /* стоимость ребра        */
} route_edge;

typedef struct {
    route_edge *edges;   /* динамический массив рёбер */
    int count;           /* число рёбер               */
    int cap;             /* вместимость массива       */
} route_adj;

struct route_graph {
    int n;                         /* число вершин              */
    int m;                         /* число рёбер               */
    int directed;                  /* 1 — ориентированный граф  */
    route_adj *adj;                /* списки смежности          */
    char (*names)[ROUTE_NAME_LEN]; /* имена вершин              */
};

typedef struct {
    double d;   /* ключ — оценка расстояния */
    int    v;   /* вершина                  */
} heap_item;

typedef struct {
    heap_item *a;
    int size;
    int cap;
} heap;

/* Заполнить имена вершин по умолчанию: "0", "1", ... */
static void set_default_names(route_graph *g)
{
    int i;
    for (i = 0; i < g->n; i++)
        snprintf(g->names[i], ROUTE_NAME_LEN, "%d", i);
}

route_graph *route_graph_create(int n, int directed)
{
    route_graph *g = NULL;

    if (n > 0)
        g = calloc(1, sizeof *g);

    if (g != NULL) {
        g->n = n;
        g->directed = directed ? 1 : 0;
        g->adj = calloc((size_t)n, sizeof *g->adj);
        g->names = calloc((size_t)n, sizeof *g->names);
        if (g->adj == NULL || g->names == NULL) {
            free(g->adj);
            free(g->names);
            free(g);
            g = NULL;
        } else {
            set_default_names(g);
        }
    }
    return g;
}

void route_graph_free(route_graph *g)
{
    int i;
    if (g != NULL) {
        for (i = 0; i < g->n; i++)
            free(g->adj[i].edges);
        free(g->adj);
        free(g->names);
        free(g);
    }
}

/* Увеличить вместимость списка смежности вдвое */
static route_status adj_grow(route_adj *a)
{
    route_status st = ROUTE_OK;
    int new_cap = (a->cap > 0) ? a->cap * 2 : 4;
    route_edge *p = realloc(a->edges, (size_t)new_cap * sizeof *p);

    if (p == NULL) {
        st = ROUTE_ERR_ALLOC;
    } else {
        a->edges = p;
        a->cap = new_cap;
    }
    return st;
}

/* Добавить ребро в конец списка смежности */
static route_status adj_push(route_adj *a, int to, double cost)
{
    route_status st = ROUTE_OK;

    if (a->count == a->cap)
        st = adj_grow(a);
    if (st == ROUTE_OK) {
        a->edges[a->count].to = to;
        a->edges[a->count].cost = cost;
        a->count++;
    }
    return st;
}

/* Проверка номера вершины */
static int vertex_valid(const route_graph *g, int v)
{
    return g != NULL && v >= 0 && v < g->n;
}

route_status route_graph_add_edge(route_graph *g, int from, int to, double cost)
{
    route_status st = ROUTE_OK;

    if (!vertex_valid(g, from) || !vertex_valid(g, to) || isnan(cost) || isinf(cost))
        st = ROUTE_ERR_ARG;

    if (st == ROUTE_OK)
        st = adj_push(&g->adj[from], to, cost);

    /* Неориентированное ребро хранится в обоих списках */
    if (st == ROUTE_OK && !g->directed && from != to) {
        st = adj_push(&g->adj[to], from, cost);
        if (st != ROUTE_OK)
            g->adj[from].count--;          /* откат первой вставки */
    }

    if (st == ROUTE_OK)
        g->m++;
    return st;
}

int route_graph_vertices(const route_graph *g)    { return (g != NULL) ? g->n : 0; }
int route_graph_edges(const route_graph *g)       { return (g != NULL) ? g->m : 0; }
int route_graph_is_directed(const route_graph *g) { return (g != NULL) ? g->directed : 0; }

int route_graph_has_negative(const route_graph *g)
{
    int found = 0;
    int u = 0, k;

    while (g != NULL && !found && u < g->n) {
        k = 0;
        while (!found && k < g->adj[u].count) {
            if (g->adj[u].edges[k].cost < 0)
                found = 1;
            k++;
        }
        u++;
    }
    return found;
}

route_status route_graph_set_name(route_graph *g, int v, const char *name)
{
    route_status st = ROUTE_OK;

    if (!vertex_valid(g, v) || name == NULL) {
        st = ROUTE_ERR_ARG;
    } else {
        size_t length = strlen(name);
        if (length >= ROUTE_NAME_LEN)
            length = ROUTE_NAME_LEN - 1;
        memmove(g->names[v], name, length);
        g->names[v][length] = '\0';
    }
    return st;
}

const char *route_graph_get_name(const route_graph *g, int v)
{
    const char *name = "?";
    if (vertex_valid(g, v))
        name = g->names[v];
    return name;
}

/* Поиск имени среди первых limit вершин; -1, если не найдено */
static int find_name(const route_graph *g, const char *name, int limit)
{
    int found = -1;
    int i = 0;

    while (found < 0 && i < limit) {
        if (strcmp(g->names[i], name) == 0)
            found = i;
        i++;
    }
    return found;
}

int route_graph_find(const route_graph *g, const char *name)
{
    int v = -1;
    if (g != NULL && name != NULL)
        v = find_name(g, name, g->n);
    return v;
}

int route_graph_degree(const route_graph *g, int from)
{
    int count = 0;
    if (vertex_valid(g, from))
        count = g->adj[from].count;
    return count;
}

route_status route_graph_arc(const route_graph *g, int from, int index,
                             int *to, double *cost)
{
    route_status st = ROUTE_ERR_ARG;
    if (vertex_valid(g, from) && index >= 0 && index < g->adj[from].count
        && to != NULL && cost != NULL) {
        *to = g->adj[from].edges[index].to;
        *cost = g->adj[from].edges[index].cost;
        st = ROUTE_OK;
    }
    return st;
}

void route_graph_print(const route_graph *g, FILE *out)
{
    int u, k, v;

    if (g != NULL && out != NULL) {
        fprintf(out, "Граф: вершин %d, рёбер %d, %s\n", g->n, g->m,
                g->directed ? "ориентированный" : "неориентированный");
        for (u = 0; u < g->n; u++) {
            for (k = 0; k < g->adj[u].count; k++) {
                v = g->adj[u].edges[k].to;
                /* неориентированное ребро печатаем один раз */
                if (g->directed || v >= u)
                    fprintf(out, "  %s %s %s : %g\n", g->names[u],
                            g->directed ? "->" : "--", g->names[v],
                            g->adj[u].edges[k].cost);
            }
        }
    }
}

/* 
 *                   2. ЧТЕНИЕ ГРАФА ИЗ ФАЙЛА
 *
 * Формат (строки, начинающиеся с '#', — комментарии):
 *   N M D                       вершин, рёбер, 1 — ориентированный / 0 — нет
 *   имя_0 ... имя_{N-1}         имена вершин (без пробелов)
 *   откуда куда стоимость       M строк; вершины — по имени или номеру
 */

/* Пропустить остаток строки (комментарий) */
static void skip_line(FILE *f)
{
    int c;
    do {
        c = fgetc(f);
    } while (c != '\n' && c != EOF);
}

/* Пропустить пробелы и комментарии; вернуть первый значимый символ или EOF */
static int skip_blanks(FILE *f)
{
    int c = fgetc(f);
    while (c != EOF && (isspace(c) || c == '#')) {
        if (c == '#')
            skip_line(f);
        c = fgetc(f);
    }
    return c;
}

/* Прочитать очередное слово; вернуть 1 при успехе, 0 при конце файла */
static int read_token(FILE *f, char *buf, size_t size)
{
    size_t len = 0;
    int c = skip_blanks(f);
    int found = (c != EOF);

    while (c != EOF && !isspace(c) && c != '#') {
        if (len + 1 < size)
            buf[len++] = (char)c;
        else
            found = 0;
        c = fgetc(f);
    }
    if (c == '#')
        ungetc(c, f);           /* комментарий обработает следующий вызов */
    buf[len] = '\0';
    return found;
}

/* Преобразовать строку в целое; 1 — успешно */
static int parse_int(const char *s, int *out)
{
    char *end;
    long v;
    int ok;

    errno = 0;
    v = strtol(s, &end, 10);
    ok = (end != s && *end == '\0' && errno == 0 && (long)(int)v == v);
    if (ok)
        *out = (int)v;
    return ok;
}

/* Преобразовать строку в вещественное число; 1 — успешно */
static int parse_double(const char *s, double *out)
{
    char *end;
    double v = strtod(s, &end);
    int ok = (end != s && *end == '\0' && !isnan(v) && !isinf(v));
    if (ok)
        *out = v;
    return ok;
}

/* Прочитать слово и преобразовать его в целое */
static int read_int_token(FILE *f, int *value)
{
    char tok[ROUTE_NAME_LEN];
    return read_token(f, tok, sizeof tok) && parse_int(tok, value);
}

/* Номер вершины по имени, а если такого имени нет — по числу; -1 — ошибка */
static int resolve_vertex(const route_graph *g, const char *tok)
{
    int num;
    int v = route_graph_find(g, tok);

    if (v < 0 && parse_int(tok, &num) && vertex_valid(g, num))
        v = num;
    return v;
}

/* Шаг 1: заголовок N M D */
static route_status read_header(FILE *f, int *n, int *m, int *d)
{
    route_status st = ROUTE_ERR_FORMAT;
    if (read_int_token(f, n) && read_int_token(f, m) && read_int_token(f, d)
        && *n > 0 && *m >= 0 && (*d == 0 || *d == 1))
        st = ROUTE_OK;
    return st;
}

/* Шаг 2: имена вершин (повторяющиеся имена запрещены) */
static route_status read_names(FILE *f, route_graph *g)
{
    char tok[ROUTE_NAME_LEN];
    route_status st = ROUTE_OK;
    int i = 0;

    while (st == ROUTE_OK && i < g->n) {
        if (!read_token(f, tok, sizeof tok) || find_name(g, tok, i) >= 0)
            st = ROUTE_ERR_FORMAT;
        else
            st = route_graph_set_name(g, i, tok);
        i++;
    }
    return st;
}

/* Одно ребро: откуда куда стоимость */
static route_status read_edge(FILE *f, route_graph *g)
{
    char tok[ROUTE_NAME_LEN];
    route_status st = ROUTE_ERR_FORMAT;
    int u = -1, v = -1;
    double cost;

    if (read_token(f, tok, sizeof tok))
        u = resolve_vertex(g, tok);
    if (u >= 0 && read_token(f, tok, sizeof tok))
        v = resolve_vertex(g, tok);
    if (v >= 0 && read_token(f, tok, sizeof tok) && parse_double(tok, &cost))
        st = route_graph_add_edge(g, u, v, cost);
    return st;
}

/* Шаг 3: все M рёбер */
static route_status read_edges(FILE *f, route_graph *g, int m)
{
    route_status st = ROUTE_OK;
    int i = 0;

    while (st == ROUTE_OK && i < m) {
        st = read_edge(f, g);
        i++;
    }
    return st;
}

/* Общая часть загрузчиков путей в UTF-8 (POSIX) и UTF-16 (Windows). */
static route_status read_graph(FILE *f, route_graph **out)
{
    route_status st;
    route_graph *g = NULL;
    int n = 0, m = 0, d = 0;

    st = read_header(f, &n, &m, &d);
    if (st == ROUTE_OK) {
        g = route_graph_create(n, d);
        if (g == NULL)
            st = ROUTE_ERR_ALLOC;
    }
    if (st == ROUTE_OK)
        st = read_names(f, g);
    if (st == ROUTE_OK)
        st = read_edges(f, g, m);

    if (st == ROUTE_OK && (skip_blanks(f) != EOF || ferror(f)))
        st = ROUTE_ERR_FORMAT;
    if (st == ROUTE_OK)
        *out = g;
    else
        route_graph_free(g);
    return st;
}

static route_status load_open_graph(FILE *f, route_graph **out)
{
    route_status st = ROUTE_ERR_FILE;
    if (f != NULL) {
        st = read_graph(f, out);
        fclose(f);
    }
    return st;
}

route_status route_graph_load(const char *filename, route_graph **out)
{
    route_status st = ROUTE_ERR_ARG;
    if (out != NULL) {
        *out = NULL;
        if (filename != NULL)
            st = load_open_graph(fopen(filename, "r"), out);
    }
    return st;
}

#ifdef _WIN32
route_status route_graph_load_w(const wchar_t *filename, route_graph **out)
{
    route_status st = ROUTE_ERR_ARG;
    if (out != NULL) {
        *out = NULL;
        if (filename != NULL)
            st = load_open_graph(_wfopen(filename, L"r"), out);
    }
    return st;
}
#endif

static route_status heap_grow(heap *h)
{
    route_status st = ROUTE_OK;
    int new_cap = (h->cap > 0) ? h->cap * 2 : 16;
    heap_item *p = realloc(h->a, (size_t)new_cap * sizeof *p);

    if (p == NULL) {
        st = ROUTE_ERR_ALLOC;
    } else {
        h->a = p;
        h->cap = new_cap;
    }
    return st;
}

/* Добавить элемент и восстановить свойство кучи (просеивание вверх) */
static route_status heap_push(heap *h, double d, int v)
{
    route_status st = ROUTE_OK;
    int i;

    if (h->size == h->cap)
        st = heap_grow(h);
    if (st == ROUTE_OK) {
        i = h->size++;
        while (i > 0 && h->a[(i - 1) / 2].d > d) {
            h->a[i] = h->a[(i - 1) / 2];
            i = (i - 1) / 2;
        }
        h->a[i].d = d;
        h->a[i].v = v;
    }
    return st;
}

/* Индекс меньшего из потомков узла i; -1, если потомков нет */
static int heap_smaller_child(const heap *h, int i)
{
    int child = 2 * i + 1;

    if (child >= h->size)
        child = -1;
    else if (child + 1 < h->size && h->a[child + 1].d < h->a[child].d)
        child = child + 1;
    return child;
}

/* Извлечь минимальный элемент (просеивание вниз). Куча не пуста. */
static heap_item heap_pop(heap *h)
{
    heap_item top = h->a[0];
    heap_item last = h->a[--h->size];
    int i = 0;
    int child = heap_smaller_child(h, 0);

    while (child >= 0 && h->a[child].d < last.d) {
        h->a[i] = h->a[child];
        i = child;
        child = heap_smaller_child(h, i);
    }
    if (h->size > 0)
        h->a[i] = last;
    return top;
}

/* Выделить память под дерево путей и задать начальные значения */
static route_status tree_init(route_tree *t, int n, int source)
{
    route_status st = ROUTE_OK;
    int i;

    t->n = n;
    t->source = source;
    t->dist = malloc((size_t)n * sizeof *t->dist);
    t->prev = malloc((size_t)n * sizeof *t->prev);
    if (t->dist == NULL || t->prev == NULL) {
        route_tree_free(t);
        st = ROUTE_ERR_ALLOC;
    } else {
        for (i = 0; i < n; i++) {
            t->dist[i] = ROUTE_INF;
            t->prev[i] = -1;
        }
        t->dist[source] = 0.0;
    }
    return st;
}

/* Релаксация всех рёбер, выходящих из вершины u */
static route_status relax_neighbors(const route_graph *g, int u, route_tree *t, heap *h)
{
    route_status st = ROUTE_OK;
    int k = 0, v;
    double nd;

    while (st == ROUTE_OK && k < g->adj[u].count) {
        v = g->adj[u].edges[k].to;
        nd = t->dist[u] + g->adj[u].edges[k].cost;
        if (nd < t->dist[v]) {
            t->dist[v] = nd;
            t->prev[v] = u;
            st = heap_push(h, nd, v);
        }
        k++;
    }
    return st;
}

/* Основной цикл: извлекаем ближайшую вершину и релаксируем её соседей.
 * Устаревшие записи кучи (it.d > dist) пропускаются условием. */
static route_status dijkstra_run(const route_graph *g, route_tree *t)
{
    heap h = { NULL, 0, 0 };
    heap_item it;
    route_status st = heap_push(&h, 0.0, t->source);

    while (st == ROUTE_OK && h.size > 0) {
        it = heap_pop(&h);
        if (it.d <= t->dist[it.v])
            st = relax_neighbors(g, it.v, t, &h);
    }
    free(h.a);
    return st;
}

route_status route_dijkstra(const route_graph *g, int source, route_tree *out)
{
    route_status st = ROUTE_OK;

    if (out == NULL || !vertex_valid(g, source))
        st = ROUTE_ERR_ARG;
    else if (route_graph_has_negative(g))
        st = ROUTE_ERR_NEG_WEIGHT;

    if (st == ROUTE_OK)
        st = tree_init(out, g->n, source);
    if (st == ROUTE_OK) {
        st = dijkstra_run(g, out);
        if (st != ROUTE_OK)
            route_tree_free(out);
    }
    return st;
}

/* Один проход релаксации всех рёбер; 1 — хотя бы одно расстояние уменьшилось */
static int relax_all_edges(const route_graph *g, route_tree *t)
{
    int changed = 0;
    int u, k, v;
    double nd;

    for (u = 0; u < g->n; u++) {
        if (t->dist[u] < ROUTE_INF) {
            for (k = 0; k < g->adj[u].count; k++) {
                v = g->adj[u].edges[k].to;
                nd = t->dist[u] + g->adj[u].edges[k].cost;
                if (nd < t->dist[v]) {
                    t->dist[v] = nd;
                    t->prev[v] = u;
                    changed = 1;
                }
            }
        }
    }
    return changed;
}

/* Есть ли ребро, которое ещё можно релаксировать (признак отрицательного цикла) */
static int has_improvable_edge(const route_graph *g, const route_tree *t)
{
    int found = 0;
    int u = 0, k;

    while (!found && u < g->n) {
        k = 0;
        while (!found && t->dist[u] < ROUTE_INF && k < g->adj[u].count) {
            if (t->dist[u] + g->adj[u].edges[k].cost < t->dist[g->adj[u].edges[k].to])
                found = 1;
            k++;
        }
        u++;
    }
    return found;
}

route_status route_bellman_ford(const route_graph *g, int source, route_tree *out)
{
    route_status st = ROUTE_OK;
    int iter = 0;
    int changed = 1;

    if (out == NULL || !vertex_valid(g, source))
        st = ROUTE_ERR_ARG;

    if (st == ROUTE_OK)
        st = tree_init(out, g->n, source);
    if (st == ROUTE_OK) {
        /* не более V-1 проходов; досрочно — если ничего не изменилось */я
        while (changed && iter < g->n - 1) {
            changed = relax_all_edges(g, out);
            iter++;
        }
        if (has_improvable_edge(g, out)) {
            route_tree_free(out);
            st = ROUTE_ERR_NEG_CYCLE;
        }
    }
    return st;
}

static route_status matrix_alloc(route_matrix *m, int n)
{
    route_status st = ROUTE_OK;
    size_t cells = (size_t)n * (size_t)n;

    m->n = n;
    m->dist = NULL;
    m->next = NULL;
    if ((size_t)n <= (size_t)-1 / (size_t)n / sizeof *m->dist) {
        m->dist = malloc(cells * sizeof *m->dist);
        m->next = malloc(cells * sizeof *m->next);
    }
    if (m->dist == NULL || m->next == NULL) {
        route_matrix_free(m);
        st = ROUTE_ERR_ALLOC;
    }
    return st;
}

/* Начальные значения: 0 на диагонали, веса рёбер, остальное — бесконечность */
static void matrix_init(route_matrix *m, const route_graph *g)
{
    int n = m->n;
    int i, j, k, v;
    double c;

    for (i = 0; i < n; i++) {
        for (j = 0; j < n; j++) {
            m->dist[(size_t)i * n + j] = (i == j) ? 0.0 : ROUTE_INF;
            m->next[(size_t)i * n + j] = (i == j) ? i : -1;
        }
    }
    for (i = 0; i < n; i++) {
        for (k = 0; k < g->adj[i].count; k++) {
            v = g->adj[i].edges[k].to;
            c = g->adj[i].edges[k].cost;
            if (c < m->dist[(size_t)i * n + v]) {       /* из кратных рёбер — дешёвое */
                m->dist[(size_t)i * n + v] = c;
                m->next[(size_t)i * n + v] = v;
            }
        }
    }
}

/* Основной тройной цикл: разрешаем путям проходить через вершину k */
static void floyd_relax(route_matrix *m)
{
    int n = m->n;
    int i, j, k;
    double dik, dkj;

    for (k = 0; k < n; k++) {
        for (i = 0; i < n; i++) {
            dik = m->dist[(size_t)i * n + k];
            for (j = 0; j < n; j++) {
                dkj = m->dist[(size_t)k * n + j];
                if (dik < ROUTE_INF && dkj < ROUTE_INF
                    && dik + dkj < m->dist[(size_t)i * n + j]) {
                    m->dist[(size_t)i * n + j] = dik + dkj;
                    m->next[(size_t)i * n + j] = m->next[(size_t)i * n + k];
                }
            }
        }
    }
}

/* Отрицательное число на диагонали означает отрицательный цикл */
static int has_negative_diagonal(const route_matrix *m)
{
    int found = 0;
    int i = 0;

    while (!found && i < m->n) {
        if (m->dist[(size_t)i * m->n + i] < 0)
            found = 1;
        i++;
    }
    return found;
}

route_status route_floyd_warshall(const route_graph *g, route_matrix *out)
{
    route_status st = ROUTE_OK;

    if (g == NULL || out == NULL)
        st = ROUTE_ERR_ARG;

    if (st == ROUTE_OK)
        st = matrix_alloc(out, g->n);
    if (st == ROUTE_OK) {
        matrix_init(out, g);
        floyd_relax(out);
        if (has_negative_diagonal(out)) {
            route_matrix_free(out);
            st = ROUTE_ERR_NEG_CYCLE;
        }
    }
    return st;
}

/* Сделать маршрут пустым */
static void path_reset(route_path *p)
{
    p->nodes = NULL;
    p->length = 0;
    p->cost = ROUTE_INF;
}

static route_status path_alloc(route_path *p, int len)
{
    route_status st = ROUTE_OK;

    p->nodes = malloc((size_t)len * sizeof *p->nodes);
    if (p->nodes == NULL)
        st = ROUTE_ERR_ALLOC;
    else
        p->length = len;
    return st;
}

/* Число вершин на пути source -> target по массиву prev; -1 при зацикливании */
static int tree_path_length(const route_tree *t, int target)
{
    int len = 0;
    int v = target;

    while (v != -1 && len <= t->n) {
        len++;
        v = t->prev[v];
    }
    return (v == -1) ? len : -1;
}

route_status route_tree_path(const route_tree *t, int target, route_path *out)
{
    route_status st = ROUTE_OK;
    int len = 0, i, v;

    if (t == NULL || out == NULL || t->dist == NULL || target < 0 || target >= t->n)
        st = ROUTE_ERR_ARG;

    if (st == ROUTE_OK) {
        path_reset(out);
        if (t->dist[target] >= ROUTE_INF)
            st = ROUTE_ERR_NO_PATH;
    }
    if (st == ROUTE_OK) {
        len = tree_path_length(t, target);
        if (len < 0)
            st = ROUTE_ERR_NEG_CYCLE;
    }
    if (st == ROUTE_OK)
        st = path_alloc(out, len);
    if (st == ROUTE_OK) {
        v = target;                              /* заполняем с конца */
        for (i = len - 1; i >= 0; i--) {
            out->nodes[i] = v;
            v = t->prev[v];
        }
        out->cost = t->dist[target];
    }
    return st;
}

/* Число вершин на пути from -> to по матрице next; -1 при ошибке */
static int matrix_path_length(const route_matrix *m, int from, int to)
{
    int len = 1;
    int v = from;

    while (v != to && v != -1 && len <= m->n) {
        v = m->next[(size_t)v * m->n + to];
        len++;
    }
    return (v == to) ? len : -1;
}

route_status route_matrix_path(const route_matrix *m, int from, int to, route_path *out)
{
    route_status st = ROUTE_OK;
    int len = 0, i, v;

    if (m == NULL || out == NULL || m->next == NULL
        || from < 0 || from >= m->n || to < 0 || to >= m->n)
        st = ROUTE_ERR_ARG;

    if (st == ROUTE_OK) {
        path_reset(out);
        if (m->next[(size_t)from * m->n + to] == -1)
            st = ROUTE_ERR_NO_PATH;
    }
    if (st == ROUTE_OK) {
        len = matrix_path_length(m, from, to);
        if (len < 0)
            st = ROUTE_ERR_NEG_CYCLE;
    }
    if (st == ROUTE_OK)
        st = path_alloc(out, len);
    if (st == ROUTE_OK) {
        v = from;                                /* заполняем с начала */
        for (i = 0; i < len; i++) {
            out->nodes[i] = v;
            v = m->next[(size_t)v * m->n + to];
        }
        out->cost = m->dist[(size_t)from * m->n + to];
    }
    return st;
}

/* Маршрут через дерево путей (Дейкстра или Беллман–Форд) */
static route_status find_with_tree(const route_graph *g, int from, int to,
                                   route_algorithm alg, route_path *out)
{
    route_tree t;
    route_status st;

    if (alg == ROUTE_ALG_DIJKSTRA)
        st = route_dijkstra(g, from, &t);
    else
        st = route_bellman_ford(g, from, &t);

    if (st == ROUTE_OK) {
        st = route_tree_path(&t, to, out);
        route_tree_free(&t);
    }
    return st;
}

/* Маршрут через матрицу путей (Флойд–Уоршелл) */
static route_status find_with_matrix(const route_graph *g, int from, int to,
                                     route_path *out)
{
    route_matrix m;
    route_status st = route_floyd_warshall(g, &m);

    if (st == ROUTE_OK) {
        st = route_matrix_path(&m, from, to, out);
        route_matrix_free(&m);
    }
    return st;
}

route_status route_find(const route_graph *g, int from, int to,
                        route_algorithm alg, route_path *out)
{
    route_status st = ROUTE_OK;

    if (out != NULL)
        path_reset(out);

    if (out == NULL || !vertex_valid(g, from) || !vertex_valid(g, to)
        || alg < ROUTE_ALG_AUTO || alg > ROUTE_ALG_FLOYD)
        st = ROUTE_ERR_ARG;

    if (st == ROUTE_OK) {
        if (alg == ROUTE_ALG_AUTO)
            alg = route_graph_has_negative(g) ? ROUTE_ALG_BELLMAN_FORD
                                              : ROUTE_ALG_DIJKSTRA;
        if (alg == ROUTE_ALG_FLOYD)
            st = find_with_matrix(g, from, to, out);
        else
            st = find_with_tree(g, from, to, alg, out);
    }
    return st;
}

void route_path_print(const route_graph *g, const route_path *p, FILE *out)
{
    int i;

    if (p != NULL && out != NULL && p->nodes != NULL) {
        for (i = 0; i < p->length; i++)
            fprintf(out, "%s%s", (i > 0) ? " -> " : "",
                    route_graph_get_name(g, p->nodes[i]));
        fprintf(out, "  (стоимость: %g, переходов: %d)\n", p->cost, p->length - 1);
    }
}

void route_tree_free(route_tree *t)
{
    if (t != NULL) {
        free(t->dist);
        free(t->prev);
        t->dist = NULL;
        t->prev = NULL;
        t->n = 0;
    }
}

void route_matrix_free(route_matrix *m)
{
    if (m != NULL) {
        free(m->dist);
        free(m->next);
        m->dist = NULL;
        m->next = NULL;
        m->n = 0;
    }
}

void route_path_free(route_path *p)
{
    if (p != NULL) {
        free(p->nodes);
        p->nodes = NULL;
        p->length = 0;
    }
}

const char *route_strerror(route_status st)
{
    /* порядок строк совпадает с порядком кодов в перечислении route_status */
    static const char *const messages[] = {
        "успешно",
        "недостаточно памяти",
        "неверный аргумент",
        "не удалось открыть файл",
        "ошибка формата файла",
        "отрицательный вес ребра недопустим для алгоритма Дейкстры",
        "в графе есть цикл отрицательной стоимости",
        "маршрут не существует"
    };
    const int count = (int)(sizeof messages / sizeof messages[0]);
    const char *msg = "неизвестная ошибка";

    if ((int)st >= 0 && (int)st < count)
        msg = messages[st];
    return msg;
}
