#pragma once
//I mean, it's a csv reader...But this one was not made by me.
#include <stddef.h>
#include <stdint.h>

enum : uint8_t { CSV_TRUNCATED = 1, CSV_BAD_QUOTE = 2, CSV_EXTRA_COLS = 4 };

struct CsvRow {
  static const int MAX_COLS = 16;
  const char* field[MAX_COLS];
  int count;
  uint8_t flags;
  uint32_t record;
};

template <typename Source>
class CsvReader {
 public:
  CsvReader(Source& src, char* buf, size_t cap) : src_(src), buf_(buf), cap_(cap) {}

  bool next(CsvRow& row) {
    int c = get();
    if (record_ == 0 && c == 0xEF) {
      get(); get(); c = get();
    }
    if (c < 0) return false;

    len_ = 0;
    row.count = 0;
    row.flags = 0;
    row.record = ++record_;
    size_t start = 0;
    bool quoted = false, atStart = true;

    for (;; c = get()) {
      if (quoted) {
        if (c < 0) { row.flags |= CSV_BAD_QUOTE; break; }
        if (c == '"') {
          int n = get();
          if (n == '"') put(row, '"');
          else { quoted = false; unget(n); }
        } else if (c != '\r') {
          put(row, (char)c);
        }
        continue;
      }
      if (c < 0 || c == '\n') break;
      if (c == '\r') continue;
      if (c == ',') {
        finish(row, start);
        start = len_;
        atStart = true;
        continue;
      }
      if (c == '"' && atStart) { quoted = true; atStart = false; continue; }
      atStart = false;
      put(row, (char)c);
    }
    finish(row, start);
    return true;
  }

 private:
  int get() {
    if (pending_ != -2) { int c = pending_; pending_ = -2; return c; }
    return src_.read();
  }
  void unget(int c) { pending_ = c; }

  void put(CsvRow& row, char c) {
    if (row.count >= CsvRow::MAX_COLS) { row.flags |= CSV_EXTRA_COLS; return; }
    if (len_ + CsvRow::MAX_COLS >= cap_) { row.flags |= CSV_TRUNCATED; return; }
    if (c) buf_[len_++] = c;
  }
  void finish(CsvRow& row, size_t start) {
    if (row.count >= CsvRow::MAX_COLS) { row.flags |= CSV_EXTRA_COLS; return; }
    buf_[len_++] = '\0';
    row.field[row.count++] = buf_ + start;
  }

  Source& src_;
  char* buf_;
  size_t cap_;
  size_t len_ = 0;
  uint32_t record_ = 0;
  int pending_ = -2;
};
