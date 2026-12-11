#pragma once
#include <array>
#include <cstdint>
#include <vector>

class Board
{
public:
    explicit Board(int size);

    int size() const { return size_; }
    int num_cells() const { return size_ * size_; }
    int pass_move() const { return size_ * size_; }

    int8_t at(int idx) const { return grid_[idx]; }
    void set(int idx, int8_t val) { grid_[idx] = val; }

    const std::array<int, 4> &neighbors(int idx) const { return adj_[idx]; }
    void print() const;

private:
    int size_;
    std::vector<int8_t> grid_;
    std::vector<std::array<int, 4>> adj_; // Precomputed up/down/left/right (-1 if out of bounds)
};