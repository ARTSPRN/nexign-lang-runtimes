#include "space.h"
#include <algorithm>
#include <cassert>
#include <iostream>
#include <list>
#include <unordered_set>
#include <utility>

class Heap {
    static constexpr unsigned PROMOTION_AGE = 2;
    Space nursery, spare;
    std::list<Object> old;
    std::size_t old_limit;
    std::unordered_set<Object*> remembered;

    void update_barrier(Object* owner) {
        if (!owner->old) return;
        for (Object* child : owner->children) {
            if (child && !child->old) {
                remembered.insert(owner);
                return;
            }
        }
        remembered.erase(owner);
    }

    // При тесном old проверяем место для всей партии до изменения адресов
    std::size_t count_promotions() const {
        std::vector<Object*> pending;
        std::unordered_set<Object*> seen;
        auto visit = [&](Object* obj) {
            if (obj && !obj->old && seen.insert(obj).second) pending.push_back(obj);
        };
        for (Object* root : roots) visit(root);
        for (Object* owner : remembered) {
            for (Object* child : owner->children) visit(child);
        }
        std::size_t count = 0;
        while (!pending.empty()) {
            Object* obj = pending.back();
            pending.pop_back();
            if (obj->age + 1 == PROMOTION_AGE) ++count;
            for (Object* child : obj->children) visit(child);
        }
        return count;
    }

public:
    std::vector<Object*> roots;

    Heap(std::size_t young_size, std::size_t old_size)
        : nursery(young_size), spare(young_size), old_limit(old_size) {}

    void set_child(Object* owner, std::size_t field, Object* target) {
        owner->children.at(field) = target;
        update_barrier(owner);
    }

    std::size_t major() {
        std::vector<Object*> pending;
        auto visit = [&](Object* obj) {
            if (obj && obj->old && !obj->marked) {
                obj->marked = true;
                pending.push_back(obj);
            }
        };
        for (Object* root : roots) visit(root);
        for (std::size_t i = 0; i < nursery.free; ++i) {
            for (Object* child : nursery.slots[i].children) visit(child);
        }
        while (!pending.empty()) {
            Object* obj = pending.back();
            pending.pop_back();
            for (Object* child : obj->children) visit(child);
        }
        std::erase_if(remembered, [](Object* obj) { return !obj->marked; });
        return old.remove_if([](Object& obj) {
            if (!obj.marked) return true;
            obj.marked = false;
            return false;
        });
    }

    void minor() {
        std::size_t available = old_limit - old.size();
        if (nursery.free > available && count_promotions() > available) {
            major();
            if (count_promotions() > old_limit - old.size()) {
                throw std::overflow_error("out of memory: old generation is full");
            }
        }

        std::vector<Object*> promoted;
        auto copy = [&](Object* obj) -> Object* {
            if (!obj || obj->old) return obj;
            if (obj->forward) return obj->forward;
            if (obj->age + 1 == PROMOTION_AGE) {
                Object* dst = &old.emplace_back(*obj);
                dst->old = true;
                obj->forward = dst;
                promoted.push_back(dst);
            } else {
                spare.copy(obj);
            }
            ++obj->forward->age;
            return obj->forward;
        };

        auto scan_fields = [&](Object* obj) {
            for (Object*& child : obj->children) child = copy(child);
            update_barrier(obj);
        };
        // При сканировании последняя молодая ссылка может стать старой
        std::vector<Object*> owners(remembered.begin(), remembered.end());
        for (Object*& root : roots) root = copy(root);
        for (Object* owner : owners) scan_fields(owner);

        std::size_t scan = 0, next_promoted = 0;
        while (scan < spare.free || next_promoted < promoted.size()) {
            if (scan < spare.free) scan_fields(&spare.slots[scan++]);
            else scan_fields(promoted[next_promoted++]);
        }
        std::swap(nursery, spare);
        spare.free = 0;
    }

    Object* allocate(int id) {
        if (nursery.free == nursery.slots.size()) minor();
        return nursery.append(Object{id});
    }

    std::size_t young_count() const { return nursery.free; }
    std::size_t old_count() const { return old.size(); }
    std::size_t remembered_count() const { return remembered.size(); }
};

int main() {
    Heap gc(4, 2);
    auto print_counts = [&] {
        std::cout << "old=" << gc.old_count() << " young=" << gc.young_count()
                  << " remembered=" << gc.remembered_count() << '\n';
    };
    gc.roots = {gc.allocate(1)};
    for (int i = 0; i < 3; ++i) gc.allocate(100 + i);
    Object* b = gc.allocate(2);  // Первая Minor GC, объект 1 ещё молодой
    assert(gc.roots[0]->age == 1 && !gc.roots[0]->old);
    gc.set_child(gc.roots[0], 0, b);
    gc.set_child(b, 0, gc.roots[0]);
    gc.minor();

    Object* a = gc.roots[0];
    b = a->children[0];
    assert(a->old && !b->old && b->id == 2 && b->children[0] == a);
    assert(gc.old_count() == 1 && gc.young_count() == 1 && gc.remembered_count() == 1);
    std::cout << "promotion: ";
    print_counts();

    gc.set_child(a, 1, b);
    gc.set_child(a, 0, nullptr);
    assert(gc.remembered_count() == 1);
    gc.set_child(a, 1, nullptr);
    assert(gc.remembered_count() == 0);
    gc.set_child(a, 0, b);
    assert(gc.remembered_count() == 1);
    gc.minor();
    b = a->children[0];
    assert(b->old && b->id == 2 && b->children[0] == a);
    assert(gc.old_count() == 2 && gc.young_count() == 0 && gc.remembered_count() == 0);
    std::cout << "after minor: ";
    print_counts();

    Object* anchor = gc.allocate(3);
    gc.set_child(anchor, 0, a);
    gc.set_child(b, 1, anchor);
    gc.roots.clear();
    auto freed = gc.major();
    assert(freed == 0 && anchor->children[0] == a && b->children[1] == anchor);
    assert(gc.young_count() == 1 && gc.remembered_count() == 1);
    std::cout << "major with young -> old: freed=" << freed << '\n';

    gc.set_child(anchor, 0, nullptr);
    gc.roots = {anchor};
    for (int i = 0; i < 1000; ++i) gc.allocate(200 + i);
    // При продвижении объекта 3 переполнится old. Major GC уберёт цикл 1 <-> 2
    assert(gc.roots[0]->old && gc.roots[0]->id == 3 && gc.old_count() == 1);
    assert(gc.remembered_count() == 0);
    gc.minor();
    assert(gc.young_count() == 0);
    std::cout << "after 1000 temporaries: ";
    print_counts();

    gc.roots.push_back(gc.allocate(4));
    gc.roots.push_back(gc.allocate(5));
    gc.minor();
    try {
        gc.minor();
        assert(false);
    } catch (const std::overflow_error& e) {
        assert(gc.old_count() == 1 && gc.young_count() == 2);
        std::cout << "promotion: " << e.what() << '\n';
    }
    gc.roots.erase(gc.roots.begin());
    gc.minor();
    assert(gc.old_count() == 2 && gc.roots[0]->old && gc.roots[1]->old);
    assert(gc.roots[0]->id == 4 && gc.roots[1]->id == 5);
    gc.roots.clear();
    freed = gc.major();
    assert(freed == 2 && gc.old_count() == 0);
    std::cout << "final major: freed=" << freed << '\n';
}
