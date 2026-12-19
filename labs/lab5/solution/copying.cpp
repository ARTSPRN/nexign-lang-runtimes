#include "space.h"
#include <cassert>
#include <iostream>
#include <utility>

struct CopyHeap {
    Space from, to;
    std::vector<Object*> roots;

    explicit CopyHeap(std::size_t capacity) : from(capacity), to(capacity) {}

    void collect() {
        for (Object*& root : roots) root = to.copy(root);
        for (std::size_t scan = 0; scan < to.free; ++scan) {
            for (Object*& child : to.slots[scan].children) child = to.copy(child);
        }
        std::swap(from, to);
        to.free = 0;
    }

    Object* allocate(int id) {
        if (from.free == from.slots.size()) collect();
        return from.append(Object{id});
    }
};

int main() {
    CopyHeap gc(4);
    Object* a = gc.allocate(1);
    Object* b = gc.allocate(2);
    a->children = {b, b};
    b->children = {a, nullptr};
    gc.allocate(3);
    gc.allocate(4);
    gc.roots = {a, nullptr, b, a};

    gc.collect();
    Object* first = gc.roots[0];
    Object* second = gc.roots[2];
    assert(gc.from.free == 2 && first == &gc.from.slots[0] && second == &gc.from.slots[1]);
    assert(first != a && second != b && first->id == 1 && second->id == 2);
    assert(!gc.roots[1] && gc.roots[3] == first);
    assert(first->children[0] == second && first->children[1] == second);
    assert(second->children[0] == first && !second->children[1]);
    std::cout << "live=" << gc.from.free << " moved=2 shared=yes cycle=yes\n";

    gc.roots.push_back(gc.allocate(5));
    gc.roots.push_back(gc.allocate(6));
    try {
        gc.allocate(7);
        assert(false);
    } catch (const std::overflow_error& e) {
        assert(gc.from.free == 4 && gc.roots[0]->children[0] == gc.roots[2]);
        std::cout << "all live: " << e.what() << '\n';
    }

    gc.roots.clear();
    Object* fresh = gc.allocate(8);
    assert(gc.from.free == 1 && fresh->id == 8 && !fresh->forward);
    std::cout << "after dropping roots: live=" << gc.from.free << '\n';

    // Отдельно проверяем границу буфера назначения на двух разных объектах
    Space small(1);
    Object left{9}, right{10};
    Object* moved = small.copy(&left);
    assert(small.copy(&left) == moved);
    try {
        small.copy(&right);
        assert(false);
    } catch (const std::overflow_error& e) {
        assert(small.free == 1 && !right.forward && moved->id == 9);
        std::cout << "to-space guard: " << e.what() << '\n';
    }
}
