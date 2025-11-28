_PHONY: all build run

all: build run

build:
	g++ -O3 -march=native -funroll-loops -std=c++23 main.cpp -o main

run:
	./main