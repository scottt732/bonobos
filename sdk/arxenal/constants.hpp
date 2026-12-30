#pragma once

#include <cstddef>

namespace arx {

// Rows that are there from the start, in the memory of the program: nothing is built when they are first used, and nothing of it is ever on the stack
template <class T> class Constants {
public:
    template <size_t N> constexpr Constants(const T (&rows)[N]) : _rows(rows), _count(N) {}
    constexpr const T *begin() const { return _rows; }
    constexpr const T *end() const { return _rows + _count; }
    constexpr size_t size() const { return _count; }
    constexpr const T &operator[](size_t index) const { return _rows[index]; }

private:
    const T *_rows;
    size_t _count;
};

} // namespace arx
