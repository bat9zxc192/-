/*
 * route.h — библиотека подпрограмм для поиска маршрута наименьшей стоимости.
 *
 * Граф хранится списками смежности. Реализованы алгоритмы:
 *   - Дейкстры (двоичная куча), O((V + E) log V), только неотрицательные веса;
 *   - Беллмана–Форда, O(V * E), допускает отрицательные веса и обнаруживает
 *     отрицательные циклы;
 *   - Флойда–Уоршелла, O(V^3), кратчайшие пути между всеми парами вершин.
 *
 * Вершины нумеруются с 0. Каждой вершине можно дать имя (например, город).
 */
#ifndef ROUTE_H
#define ROUTE_H

#include <stdio.h>
#ifdef _WIN32
#include <wchar.h>
#endif

#define ROUTE_INF      1e300   /* «бесконечная» стоимость: вершина недостижима */
#define ROUTE_NAME_LEN 64      /* максимальная длина имени вершины (с '\0')    */

/* Коды возврата всех подпрограмм библиотеки */
typedef enum {
    ROUTE_OK = 0,
    ROUTE_ERR_ALLOC,        /* не хватило памяти                               */
    ROUTE_ERR_ARG,          /* неверный аргумент (NULL, номер вне диапазона)   */
    ROUTE_ERR_FILE,         /* не удалось открыть файл                         */
    ROUTE_ERR_FORMAT,       /* ошибка формата входного файла                   */
    ROUTE_ERR_NEG_WEIGHT,   /* отрицательный вес ребра (для алгоритма Дейкстры) */
    ROUTE_ERR_NEG_CYCLE,    /* в графе есть цикл отрицательной стоимости       */
    ROUTE_ERR_NO_PATH       /* маршрута между вершинами не существует          */
} route_status;

/* Выбор алгоритма для route_find */
typedef enum {
    ROUTE_ALG_AUTO = 0,     /* Дейкстра, если нет отрицательных весов, иначе Беллман–Форд */
    ROUTE_ALG_DIJKSTRA,
    ROUTE_ALG_BELLMAN_FORD,
    ROUTE_ALG_FLOYD
} route_algorithm;

/* Граф (внутреннее устройство скрыто в route.c) */
typedef struct route_graph route_graph;

/* Найденный маршрут */
typedef struct {
    int    *nodes;   /* последовательность вершин от начальной до конечной */
    int     length;  /* количество вершин в маршруте                       */
    double  cost;    /* суммарная стоимость маршрута                       */
} route_path;

/* Дерево кратчайших путей из одной вершины (Дейкстра, Беллман–Форд) */
typedef struct {
    int     n;       /* число вершин                                   */
    int     source;  /* начальная вершина                              */
    double *dist;    /* dist[v] — стоимость пути source -> v           */
    int    *prev;    /* prev[v] — предыдущая вершина на пути (-1, если нет) */
} route_tree;

/* Матрица кратчайших путей между всеми парами (Флойд–Уоршелл) */
typedef struct {
    int     n;
    double *dist;    /* dist[i*n + j] — стоимость пути i -> j          */
    int    *next;    /* next[i*n + j] — следующая вершина после i на пути к j */
} route_matrix;

/* Работа с графом */
route_graph *route_graph_create(int n, int directed);
void         route_graph_free(route_graph *g);
route_status route_graph_add_edge(route_graph *g, int from, int to, double cost);
int          route_graph_vertices(const route_graph *g);
int          route_graph_edges(const route_graph *g);
int          route_graph_is_directed(const route_graph *g);
int          route_graph_has_negative(const route_graph *g);
route_status route_graph_set_name(route_graph *g, int v, const char *name);
const char  *route_graph_get_name(const route_graph *g, int v);
int          route_graph_find(const route_graph *g, const char *name); /* -1, если нет */
route_status route_graph_load(const char *filename, route_graph **out);
#ifdef _WIN32
/* Путь к файлу в кодировке Windows UTF-16. */
route_status route_graph_load_w(const wchar_t *filename, route_graph **out);
#endif
/* Перебор дуг одной вершины для графической оболочки. */
int          route_graph_degree(const route_graph *g, int from);
route_status route_graph_arc(const route_graph *g, int from, int index,
                             int *to, double *cost);
void         route_graph_print(const route_graph *g, FILE *out);

/* Алгоритмы */
route_status route_dijkstra(const route_graph *g, int source, route_tree *out);
route_status route_bellman_ford(const route_graph *g, int source, route_tree *out);
route_status route_floyd_warshall(const route_graph *g, route_matrix *out);

/* Восстановление маршрута */
route_status route_tree_path(const route_tree *t, int target, route_path *out);
route_status route_matrix_path(const route_matrix *m, int from, int to, route_path *out);

/* Найти маршрут наименьшей стоимости from -> to */
route_status route_find(const route_graph *g, int from, int to,
                        route_algorithm alg, route_path *out);

/* Вывод и освобождение памяти */
void route_path_print(const route_graph *g, const route_path *p, FILE *out);
void route_tree_free(route_tree *t);
void route_matrix_free(route_matrix *m);
void route_path_free(route_path *p);
const char *route_strerror(route_status st);

#endif /* ROUTE_H */
