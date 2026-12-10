import math
import tkinter as tk
from collections import Counter, defaultdict
from pathlib import Path
from tkinter import filedialog, messagebox, ttk

from bindings import Graph, Library, METHODS, ROOT, RouteError


INK = "#192e3a"
MUTED = "#496271"
PAPER = "#ffffff"
BOARD = "#f4f7f7"
TEAL = "#006c68"
LINE = "#9aacb4"
FONT = "Segoe UI"
# Координаты условной схемы для штатного примера. Рёбра и веса берутся из файла.
CITIES = {"Москва": (.07, .47), "Владимир": (.27, .72), "Ярославль": (.25, .15),
          "Иваново": (.47, .38), "Нижний_Новгород": (.56, .78),
          "Чебоксары": (.82, .69), "Казань": (.92, .25)}


def label(parent, text="", size=11, bold=False, color=INK, bg=PAPER, **options):
    return tk.Label(parent, text=text, font=(FONT, size, "bold" if bold else "normal"),
                    fg=color, bg=bg, anchor="w", **options)


def display_name(name):
    return name.replace("_", " ")


def button(parent, text, command, primary=False):
    return tk.Button(parent, text=text, command=command, font=(FONT, 10, "bold"),
                     bg=TEAL if primary else "#e9eff0", fg="white" if primary else INK,
                     activebackground="#175955" if primary else "#d4dfe0",
                     activeforeground="white" if primary else INK,
                     relief="flat", bd=0, padx=12, pady=6, cursor="hand2")


class RouteWindow:
    def __init__(self, root, library):
        self.root, self.library = root, library
        self.graph, self.nodes = None, []
        root.title("Поиск маршрута")
        root.geometry("920x540")
        root.minsize(820, 515)
        root.configure(bg=PAPER)
        root.columnconfigure(0, weight=1)
        root.rowconfigure(1, weight=1)
        top = tk.Frame(root, bg=PAPER, padx=18, pady=10)
        top.grid(row=0, column=0, sticky="ew")
        label(top, "Маршрут наименьшей стоимости", 17, True).pack(side="left")
        button(top, "Открыть граф…", self.open_file).pack(side="right")
        body = tk.Frame(root, bg=BOARD)
        body.grid(row=1, column=0, sticky="nsew")
        body.columnconfigure(1, weight=1)
        body.rowconfigure(0, weight=1)
        controls = tk.Frame(body, bg=PAPER, padx=18, pady=6)
        controls.grid(row=0, column=0, sticky="ns")
        self.start = self.selector(controls, "Откуда")
        self.end = self.selector(controls, "Куда")
        self.method = self.selector(controls, "Алгоритм")
        self.method.configure(values=METHODS)
        self.method.current(0)
        self.search = button(controls, "Найти маршрут", self.calculate, True)
        self.search.pack(fill="x", pady=(12, 5))
        self.compare_button = button(controls, "Сравнить методы", self.compare)
        self.compare_button.pack(fill="x")
        for control in (self.start, self.end, self.method):
            control.bind("<<ComboboxSelected>>", self.reset)
        map_area = tk.Frame(body, bg=BOARD, padx=12, pady=10)
        map_area.grid(row=0, column=1, sticky="nsew")
        self.file_label = label(map_area, size=10, color=MUTED, bg=BOARD)
        self.file_label.pack(anchor="w")
        self.canvas = tk.Canvas(map_area, bg=BOARD, highlightthickness=0)
        self.canvas.pack(fill="both", expand=True)
        self.canvas.bind("<Configure>", self.draw)
        result = tk.Frame(root, bg=PAPER, padx=18, pady=9)
        result.grid(row=2, column=0, sticky="ew")
        self.summary = label(result, size=13, bold=True)
        self.summary.pack(anchor="w")
        self.detail = label(result, size=11, color=MUTED, wraplength=840, justify="left")
        self.detail.pack(anchor="w", pady=(3, 0))
        root.protocol("WM_DELETE_WINDOW", self.close)
        self.load_file(ROOT / "graph.txt")

    def selector(self, parent, title):
        label(parent, title, 10, True).pack(anchor="w", pady=(8, 2))
        box = ttk.Combobox(parent, width=22, state="readonly", font=(FONT, 10))
        box.pack(fill="x", ipady=2)
        return box

    def open_file(self):
        path = filedialog.askopenfilename(parent=self.root, title="Открыть файл графа",
                                          filetypes=[("Текстовый граф", "*.txt"),
                                                     ("Все файлы", "*.*")])
        if path:
            self.load_file(Path(path))

    def load_file(self, filename):
        try:
            graph = Graph(self.library, filename)
        except (RouteError, OSError, UnicodeError) as error:
            messagebox.showerror("Ошибка загрузки", str(error), parent=self.root)
        else:
            if self.graph:
                self.graph.close()
            self.graph = graph
            names = [display_name(n) for n in graph.names]
            for box in (self.start, self.end):
                box.configure(values=names)
            self.start.current(0)
            self.end.current(len(names) - 1)
            kind = "ориентированный" if graph.directed else "неориентированный"
            self.file_label.configure(text=f"{filename.name}   ·   Вершин: {len(names)}   ·   "
                                           f"Рёбер: {graph.edge_count}   ·   {kind}")
            self.reset()

    def reset(self, event=None):
        self.nodes = []
        self.summary.configure(text="Маршрут не рассчитан", fg=INK)
        self.detail.configure(text="Выберите пункты и нажмите «Найти маршрут».")
        self.draw()

    def calculate(self):
        if self.graph:
            try:
                self.nodes, cost = self.graph.find(self.start.current(), self.end.current(),
                                                   self.method.current())
            except RouteError as error:
                self.nodes = []
                self.summary.configure(text="Расчёт не выполнен", fg="#93412e")
                self.detail.configure(text=str(error).capitalize())
            else:
                self.summary.configure(text=f"Стоимость: {cost:g}     ·     "
                                            f"Переходов: {len(self.nodes) - 1}", fg=TEAL)
                self.detail.configure(text=" → ".join(display_name(self.graph.names[v])
                                                      for v in self.nodes))
            self.draw()

    def compare(self):
        if self.graph:
            win = tk.Toplevel(self.root)
            win.title("Сравнение методов")
            win.transient(self.root)
            panel = tk.Frame(win, bg=PAPER, padx=16, pady=12)
            panel.pack(fill="both", expand=True)
            title = self.start.get() + " → " + self.end.get()
            label(panel, title, 14, True).grid(row=0, column=0, columnspan=3, sticky="w", pady=5)
            for column, text in enumerate(("Метод", "Стоимость", "Переходы")):
                label(panel, text, 10, True, MUTED).grid(row=1, column=column, sticky="w", padx=7)
            for method in range(1, len(METHODS)):
                label(panel, METHODS[method]).grid(row=method+1, column=0, sticky="w", padx=7, pady=4)
                try:
                    nodes, cost = self.graph.find(self.start.current(), self.end.current(), method)
                except RouteError as error:
                    label(panel, str(error), 10, wraplength=280).grid(row=method+1, column=1, columnspan=2)
                else:
                    label(panel, f"{cost:g}").grid(row=method+1, column=1)
                    label(panel, str(len(nodes)-1)).grid(row=method+1, column=2)
            button(panel, "Закрыть", win.destroy).grid(row=5, column=2, pady=(8, 0))

    def draw(self, event=None):
        canvas, graph = self.canvas, self.graph
        canvas.delete("all")
        if graph and not graph.drawable:
            canvas.create_text(canvas.winfo_width()/2, canvas.winfo_height()/2,
                               text="Схема доступна до 36 вершин и 100 рёбер.\nПоиск маршрута доступен.",
                               fill=MUTED, font=(FONT, 11), justify="center")
        elif graph and canvas.winfo_width() > 20:
            width, height = canvas.winfo_width(), canvas.winfo_height()
            count = len(graph.names)
            if set(graph.names) == set(CITIES):
                coords = [CITIES[n] for n in graph.names]
            else:
                coords = [(.5 + .44 * math.sin(i*math.tau/count),
                           .5 - .41 * math.cos(i*math.tau/count)) for i in range(count)]
                if count == 1:
                    coords = [(.5, .5)]
            points = [(32 + x*(width-64), 22 + y*(height-62)) for x,y in coords]
            self.draw_edges(points)
            for i,(x,y) in enumerate(points):
                on_path = i in self.nodes
                canvas.create_oval(x-7,y-7,x+7,y+7,fill=TEAL if on_path else PAPER,
                                   outline=TEAL if on_path else MUTED,width=2)
                self.tag(x,y+19,display_name(graph.names[i]),bold=True)

    def tag(self, x, y, text, bold=False):
        item = self.canvas.create_text(x,y,text=text,fill=INK if bold else MUTED,
                                       font=(FONT,10 if bold else 9,"bold" if bold else "normal"))
        x1,y1,x2,y2 = self.canvas.bbox(item)
        bg = self.canvas.create_rectangle(x1-2,y1,x2+2,y2,fill=BOARD,outline="")
        self.canvas.tag_lower(bg,item)

    def draw_edges(self, points):
        graph, canvas = self.graph, self.canvas
        route = set(zip(self.nodes,self.nodes[1:]))
        pairs = Counter(tuple(sorted((u,v))) for u,v,w in graph.edges)
        cheapest = {}
        for u,v,w in graph.edges:
            cheapest[u,v] = min(w,cheapest.get((u,v),w))
        used = defaultdict(int)
        tags = []
        for u,v,w in graph.edges:
            a,b = sorted((u,v))
            order = used[a,b]
            used[a,b] += 1
            x1,y1 = points[u]
            x2,y2 = points[v]
            active = ((u,v) in route or (not graph.directed and (v,u) in route)) and w == cheapest[u,v]
            color = TEAL if active else LINE
            weight = 4 if active else 2
            if u == v:
                r = 14 + order*7
                canvas.create_arc(x1-r,y1-2*r,x1+r,y1+2,start=0,extent=340,style="arc",
                                  outline=color,width=weight)
                tags.append((x1,y1-2*r,w))
            else:
                length = math.hypot(x2-x1,y2-y1)
                dx,dy = (x2-x1)/length,(y2-y1)/length
                offset = (order-(pairs[a,b]-1)/2)*28*(1 if u==a else -1)
                mx,my = (x1+x2)/2-dy*offset,(y1+y2)/2+dx*offset
                canvas.create_line(x1+dx*8,y1+dy*8,mx,my,x2-dx*9,y2-dy*9,
                                   smooth=True,fill=color,width=weight,
                                   arrow="last" if graph.directed else "none")
                tags.append(((x1+x2)/2-dy*offset/2,(y1+y2)/2+dx*offset/2,w))
        for x,y,w in tags:
            self.tag(x,y,f"{w:g}")

    def close(self):
        if self.graph:
            self.graph.close()
        self.root.destroy()


if __name__ == "__main__":
    root = tk.Tk()
    try:
        window = RouteWindow(root, Library())
    except (OSError, AttributeError) as error:
        messagebox.showerror("Ошибка библиотеки", str(error), parent=root)
        root.destroy()
    else:
        root.mainloop()
