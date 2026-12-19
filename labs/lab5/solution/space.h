#pragma once

#include <array>
#include <cstddef>
#include <stdexcept>
#include <vector>

// У объекта два поля-ссылки. Весь объект помещается в одну ячейку буфера
struct Object {
    int id = 0;
    std::array<Object*, 2> children{};
    Object* forward = nullptr;
    unsigned age = 0;
    bool old = false;
    bool marked = false;
};

struct Space {
    std::vector<Object> slots;
    std::size_t free = 0;

    explicit Space(std::size_t capacity) : slots(capacity) {}

    Object* append(const Object& obj) {
        if (free == slots.size()) throw std::overflow_error("out of memory: space is full");
        slots[free] = obj;
        return &slots[free++];
    }

    Object* copy(Object* obj) {
        if (!obj) return nullptr;
        if (obj->forward) return obj->forward;
        obj->forward = append(*obj);
        return obj->forward;
    }
};
