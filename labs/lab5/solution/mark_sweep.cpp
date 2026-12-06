#include <algorithm>
#include <cassert>
#include <iostream>
#include <memory>
#include <set>
#include <vector>

struct Object {
    char name;
    bool marked = false;
    std::vector<Object*> children;
};

std::vector<std::unique_ptr<Object>> heap;
std::vector<Object*> roots;

Object* allocate(char name) {
    heap.push_back(std::make_unique<Object>(name));
    return heap.back().get();
}

void mark() {
    std::vector<Object*> pending;
    auto visit = [&](Object* obj) {
        if (obj && !obj->marked) {
            obj->marked = true;
            pending.push_back(obj);
        }
    };
    for (Object* root : roots) visit(root);
    while (!pending.empty()) {
        Object* obj = pending.back();
        pending.pop_back();
        for (Object* child : obj->children) visit(child);
    }
}

std::size_t sweep() {
    return std::erase_if(heap, [](const auto& obj) {
        if (!obj->marked) return true;
        obj->marked = false;
        return false;
    });
}

std::size_t collect() {
    mark();
    return sweep();
}

void check_heap(const std::set<char>& expected) {
    std::set<char> names;
    std::set<Object*> addresses;
    for (const auto& obj : heap) {
        names.insert(obj->name);
        addresses.insert(obj.get());
        assert(!obj->marked);
    }
    assert(names == expected && heap.size() == expected.size());
    for (Object* root : roots) assert(!root || addresses.contains(root));
    for (const auto& obj : heap) {
        for (Object* child : obj->children) assert(!child || addresses.contains(child));
    }
}

int main() {
    Object* a = allocate('A');
    Object* b = allocate('B');
    Object* c = allocate('C');
    Object* d = allocate('D');
    Object* e = allocate('E');
    a->children = {b, c, nullptr};
    b->children = {a, c};
    d->children = {e};
    e->children = {d};
    roots = {a, nullptr, a};

    auto freed = collect();
    check_heap({'A', 'B', 'C'});
    assert(freed == 2);
    std::cout << "freed=" << freed << " live=A B C\n";

    roots = {c};
    freed = collect();
    check_heap({'C'});
    assert(freed == 2);
    std::cout << "freed=" << freed << " live=C\n";

    roots.clear();
    freed = collect();
    check_heap({});
    assert(freed == 1);
    std::cout << "freed=" << freed << " live=empty\n";
}
