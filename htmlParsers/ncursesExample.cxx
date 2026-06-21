/*
 * File: ncursesExample.cxx
 * Author: praveen
 * Created: 2026-06-19 19:48:10
 * Copyright (c) 2026 DATANEXT SYSTEMS PRIVATE LIMITED, Bengaluru, India.
 *
 * $Log: ncursesExample.cxx,v $
 * Revision 1.1  2026/06/19 14:18:33  praveen
 * Initial revision
 *
 */

#include <ncurses.h> // ncursesw (wide char support)
#include <wchar.h>
#include <unistd.h>

class ScreenBuffer {
public:
    ScreenBuffer(int cols, int rows)
        : cols_(cols), rows_(rows), buf_(rows, std::wstring(cols, L' ')) {}

    // Place a UTF-8 string at (x,y). x and y are 0-based column,row.
    void printAt(int x, int y, const std::string &utf8) {
        if (x < 0 || y < 0 || y >= rows_) return;
        // Convert UTF-8 to wide string
        std::mbstate_t state{};
        const char *src = utf8.c_str();
        size_t src_len = utf8.size();
        std::vector<wchar_t> wtmp(src_len + 1);
        size_t ret = mbsrtowcs(wtmp.data(), &src, src_len, &state);
        if (ret == (size_t)-1) {
            // conversion failed; ignore or replace with '?'
            return;
        }
        std::wstring wstr(wtmp.data(), ret);

        int cx = x;
        for (wchar_t wc : wstr) {
            if (cx >= cols_) break;
            int w = wcwidth(wc);
            if (w < 0) w = 1; // nonprintable -> treat as width 1
            // If wide char would overflow, stop
            if (cx + w > cols_) break;
            // Place character; for wide chars we place the char and pad next cell with a placeholder (L' ')
            buf_[y][cx] = wc;
            // For multi-column characters, mark following cells with a special filler (here L'\0' to indicate continuation)
            for (int k = 1; k < w; ++k) {
                if (cx + k < cols_) buf_[y][cx + k] = L'\0';
            }
            cx += w;
        }
    }

    // Draw the buffer to the terminal using ncurses
    void flushToTerminal() {
        for (int r = 0; r < rows_; ++r) {
            move(r, 0);
            int c = 0;
            while (c < cols_) {
                wchar_t wc = buf_[r][c];
                if (wc == L'\0') {
                    // continuation cell: print nothing (advance)
                    addch(' ');
                    ++c;
                    continue;
                }
                // print wide char at current position
                wchar_t out[2] = { wc, L'\0' };
                // Use addwstr to print wide string
                mvaddwstr(r, c, out);
                int w = wcwidth(wc);
                if (w < 1) w = 1;
                c += w;
            }
        }
        refresh();
    }

    // Clear buffer and terminal
    void clearAll() {
        for (auto &row : buf_) row.assign(cols_, L' ');
        clear();
    }

    int cols() const { return cols_; }
    int rows() const { return rows_; }

private:
    int cols_, rows_;
    std::vector<std::wstring> buf_;
};
