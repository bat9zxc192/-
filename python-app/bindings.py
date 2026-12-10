import ctypes as C
import os
from pathlib import Path


ROOT = Path(__file__).resolve().parent
METHODS = ("Автоматически", "Дейкстра", "Беллман–Форд", "Флойд–Уоршелл")


class RouteError(Exception):
    """Библиотека вернула код ошибки."""


class RoutePath(C.Structure):
    _fields_ = [("nodes", C.POINTER(C.c_int)), ("length", C.c_int),
                ("cost", C.c_double)]


class Library:
    def __init__(self):
        windows = os.name == "nt"
        self.api = C.CDLL(str(ROOT / "bin" / ("route.dll" if windows else "libroute.so")))
        graph = C.c_void_p
        integer = C.c_int
        number = C.c_double
        self.load = self.api.route_graph_load_w if windows else self.api.route_graph_load
        self.load.argtypes = [C.c_wchar_p if windows else C.c_char_p, C.POINTER(graph)]
        self.load.restype = integer
        signatures = {
            "route_graph_free": ([graph], None),
            "route_graph_vertices": ([graph], integer),
            "route_graph_edges": ([graph], integer),
            "route_graph_is_directed": ([graph], integer),
            "route_graph_get_name": ([graph, integer], C.c_char_p),
            "route_graph_degree": ([graph, integer], integer),
            "route_graph_arc": ([graph, integer, integer, C.POINTER(integer),
                                 C.POINTER(number)], integer),
            "route_find": ([graph, integer, integer, integer, C.POINTER(RoutePath)], integer),
            "route_path_free": ([C.POINTER(RoutePath)], None),
            "route_strerror": ([integer], C.c_char_p),
        }
        for name, (arguments, result) in signatures.items():
            function = getattr(self.api, name)
            function.argtypes = arguments
            function.restype = result

    def check(self, status):
        if status:
            raise RouteError(self.api.route_strerror(status).decode("utf-8"))


class Graph:
    def __init__(self, library, filename):
        self.lib = library
        self.api = library.api
        self.handle = C.c_void_p()
        path = str(filename) if os.name == "nt" else os.fsencode(filename)
        self.lib.check(self.lib.load(path, C.byref(self.handle)))
        try:
            n = self.api.route_graph_vertices(self.handle)
            self.names = [self.api.route_graph_get_name(self.handle, i).decode("utf-8")
                          for i in range(n)]
            self.edge_count = self.api.route_graph_edges(self.handle)
            self.directed = bool(self.api.route_graph_is_directed(self.handle))
            self.edges = []
            self.drawable = n <= 36 and self.edge_count <= 100
            if self.drawable:
                self._read_edges()
        except Exception:
            self.close()
            raise

    def _read_edges(self):
        end, cost = C.c_int(), C.c_double()
        for start in range(len(self.names)):
            for index in range(self.api.route_graph_degree(self.handle, start)):
                status = self.api.route_graph_arc(self.handle, start, index,
                                                  C.byref(end), C.byref(cost))
                self.lib.check(status)
                if self.directed or start <= end.value:
                    self.edges.append((start, end.value, cost.value))

    def find(self, start, end, method):
        path = RoutePath()
        status = self.api.route_find(self.handle, start, end,
                                     method, C.byref(path))
        self.lib.check(status)
        try:
            nodes = list(path.nodes[:path.length])
            cost = path.cost
        finally:
            self.api.route_path_free(C.byref(path))
        return nodes, cost

    def close(self):
        if self.handle:
            self.api.route_graph_free(self.handle)
            self.handle = C.c_void_p()
