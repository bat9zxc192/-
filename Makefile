CC      = gcc
CFLAGS  = -std=c99 -Wall -Wextra -pedantic -O2
LDLIBS  = -lm

all: libroute.a route_demo tests

libroute.a: route.o
	ar rcs $@ $^

route.o: route.c route.h
	$(CC) $(CFLAGS) -c route.c

route_demo: main.c libroute.a
	$(CC) $(CFLAGS) main.c -L. -lroute $(LDLIBS) -o $@

tests: tests.c libroute.a
	$(CC) $(CFLAGS) tests.c -L. -lroute $(LDLIBS) -o $@

check: tests
	./tests

clean:
	rm -f *.o libroute.a route_demo tests

.PHONY: all check clean

bin/libroute.so: route.c route.h
	mkdir -p bin
	$(CC) $(CFLAGS) -fPIC -shared route.c -o $@ $(LDLIBS)
