#include "board.h"
#include <iostream>

Board::Board(int size) : size_(size), grid_(size * size, 0), adj_(size * size)
{
    for (int r = 0; r < size_; ++r)
    {
        for (int c = 0; c < size_; ++c)
        {
            int idx = r * size_ + c;
            adj_[idx][0] = (r > 0) ? (r - 1) * size_ + c : -1;
            adj_[idx][1] = (r + 1 < size_) ? (r + 1) * size_ + c : -1;
            adj_[idx][2] = (c > 0) ? r * size_ + (c - 1) : -1;
            adj_[idx][3] = (c + 1 < size_) ? r * size_ + (c + 1) : -1;
        }
    }
}

void Board::print() const
{
    for (int r = 0; r < size_; ++r)
    {
        for (int c = 0; c < size_; ++c)
        {
            int8_t v = grid_[r * size_ + c];
            char ch = (v == 1) ? 'X' : (v == -1 ? 'O' : '.');
            std::cout << ch << ' ';
        }
        std::cout << '\n';
    }
}