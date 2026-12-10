/*
 * tests.c — автоматические тесты библиотеки route.
 * Макрос CHECK подсчитывает пройденные и проваленные проверки.
 */
#include <stdio.h>
#include <math.h>
#include <time.h>
#include <string.h>
#include "route.h"

static int failed = 0, passed = 0;

#define CHECK(cond) do { \
    if (cond) passed++; \
    else { failed++; printf("ПРОВАЛ: %s (строка %d)\n", #cond, __LINE__); } \
} while (0)

static int same(double a, double b) { return fabs(a - b) < 1e-9; }

/* Классический пример: 0->1 (4), 0->2 (1), 2->1 (2), 1->3 (1), 2->3 (5) */
static route_graph *sample(void)
{
    route_graph *g = route_graph_create(5, 1);
    route_graph_add_edge(g, 0, 1, 4);
    route_graph_add_edge(g, 0, 2, 1);
    route_graph_add_edge(g, 2, 1, 2);
    route_graph_add_edge(g, 1, 3, 1);
    route_graph_add_edge(g, 2, 3, 5);
    return g;                                   /* вершина 4 изолирована */
}

static void test_all_algorithms_agree(void)
{
    route_graph *g = sample();
    route_algorithm algs[] = { ROUTE_ALG_DIJKSTRA, ROUTE_ALG_BELLMAN_FORD,
                               ROUTE_ALG_FLOYD, ROUTE_ALG_AUTO };
    int a;
    for (a = 0; a < 4; a++) {
        route_path p;
        CHECK(route_find(g, 0, 3, algs[a], &p) == ROUTE_OK);
        CHECK(same(p.cost, 4.0));
        CHECK(p.length == 4);
        CHECK(p.nodes[0] == 0 && p.nodes[1] == 2 && p.nodes[2] == 1 && p.nodes[3] == 3);
        route_path_free(&p);
        CHECK(route_find(g, 0, 4, algs[a], &p) == ROUTE_ERR_NO_PATH);
        CHECK(route_find(g, 0, 0, algs[a], &p) == ROUTE_OK);
        CHECK(p.length == 1 && same(p.cost, 0));
        route_path_free(&p);
    }
    route_graph_free(g);
}

static void test_negative_weights(void)
{
    route_graph *g = route_graph_create(3, 1);
    route_path p;
    route_graph_add_edge(g, 0, 1, 5);
    route_graph_add_edge(g, 0, 2, 2);
    route_graph_add_edge(g, 1, 2, -4);

    CHECK(route_find(g, 0, 2, ROUTE_ALG_DIJKSTRA, &p) == ROUTE_ERR_NEG_WEIGHT);
    CHECK(route_find(g, 0, 2, ROUTE_ALG_AUTO, &p) == ROUTE_OK);
    CHECK(same(p.cost, 1.0) && p.length == 3);
    route_path_free(&p);
    CHECK(route_find(g, 0, 2, ROUTE_ALG_FLOYD, &p) == ROUTE_OK);
    CHECK(same(p.cost, 1.0));
    route_path_free(&p);

    route_graph_add_edge(g, 2, 1, 1);           /* цикл 1->2->1 стоимостью -3 */
    CHECK(route_find(g, 0, 2, ROUTE_ALG_BELLMAN_FORD, &p) == ROUTE_ERR_NEG_CYCLE);
    CHECK(route_find(g, 0, 2, ROUTE_ALG_FLOYD, &p) == ROUTE_ERR_NEG_CYCLE);
    route_graph_free(g);
}

static void test_undirected_and_names(void)
{
    route_graph *g = route_graph_create(3, 0);
    route_path p;
    route_graph_set_name(g, 0, "A");
    route_graph_set_name(g, 1, "B");
    route_graph_set_name(g, 2, "C");
    route_graph_add_edge(g, 0, 1, 3);
    route_graph_add_edge(g, 1, 2, 3);
    route_graph_add_edge(g, 0, 2, 10);
    CHECK(route_graph_find(g, "C") == 2);
    CHECK(route_graph_find(g, "Z") == -1);
    CHECK(route_find(g, 2, 0, ROUTE_ALG_DIJKSTRA, &p) == ROUTE_OK);   /* в обратную сторону */
    CHECK(same(p.cost, 6.0) && p.nodes[1] == 1);
    route_path_free(&p);
    route_graph_free(g);
}

static void test_bad_arguments(void)
{
    route_graph *g = route_graph_create(2, 1), *loaded;
    route_path p;
    CHECK(route_graph_create(0, 1) == NULL);
    CHECK(route_graph_add_edge(g, 0, 5, 1) == ROUTE_ERR_ARG);
    CHECK(route_graph_add_edge(NULL, 0, 1, 1) == ROUTE_ERR_ARG);
    CHECK(route_find(g, -1, 1, ROUTE_ALG_AUTO, &p) == ROUTE_ERR_ARG);
    CHECK(route_graph_load("нет_такого_файла.txt", &loaded) == ROUTE_ERR_FILE);
    route_graph_free(g);
}

static void test_load_file(void)
{
    route_graph *g = NULL;
    route_path p;
    int expected[] = {0, 1, 4, 5, 6};
    int method, step;
    CHECK(route_graph_load("graph.txt", &g) == ROUTE_OK);
    if (g != NULL) {
        CHECK(route_graph_vertices(g) == 7);
        CHECK(route_graph_edges(g) == 10);
        for (method = ROUTE_ALG_AUTO; method <= ROUTE_ALG_FLOYD; method++) {
            route_status st = route_find(g, route_graph_find(g, "Москва"),
                                         route_graph_find(g, "Казань"), method, &p);
            CHECK(st == ROUTE_OK);
            if (st == ROUTE_OK) {
                CHECK(same(p.cost, 800.0));
                CHECK(p.length == 5);
                if (p.length == 5) {
                    for (step = 0; step < 5; step++)
                        CHECK(p.nodes[step] == expected[step]);
                }
                route_path_free(&p);
            }
        }
        route_graph_free(g);
    }
}

/* Время одного запроса по уже построенной цепи из 100 000 вершин. */
static int benchmark(void)
{
    const int n = 100000;
    route_graph *g = route_graph_create(n, 1);
    route_status st = (g != NULL) ? ROUTE_OK : ROUTE_ERR_ALLOC;
    int i, run;
    for (i = 1; st == ROUTE_OK && i < n; i++)
        st = route_graph_add_edge(g, i - 1, i, 1.0);
    for (run = 1; st == ROUTE_OK && run <= 5; run++) {
        route_path path;
        clock_t start = clock();
        st = route_find(g, 0, n - 1, ROUTE_ALG_DIJKSTRA, &path);
        if (st == ROUTE_OK) {
            double seconds = (double)(clock() - start) / CLOCKS_PER_SEC;
            printf("%d: %.6f s, cost %.0f, hops %d\n",
                   run, seconds, path.cost, path.length - 1);
            if (path.length != n || !same(path.cost, n - 1))
                st = ROUTE_ERR_ARG;
            route_path_free(&path);
        }
    }
    route_graph_free(g);
    return st == ROUTE_OK ? 0 : 1;
}

int main(int argc, char **argv)
{
    int code;
    if (argc == 2 && strcmp(argv[1], "--bench") == 0) {
        code = benchmark();
    } else {
        test_all_algorithms_agree();
        test_negative_weights();
        test_undirected_and_names();
        test_bad_arguments();
        test_load_file();
        printf("Пройдено проверок: %d, провалено: %d\n", passed, failed);
        code = (failed > 0) ? 1 : 0;
    }
    return code;
}
