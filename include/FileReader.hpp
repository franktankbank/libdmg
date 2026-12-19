#pragma once

#include "Reader.hpp"
#include <cstdint>
#include <string>

class FileReader : public Reader {
  public:
    explicit FileReader(const std::string &path);
    ~FileReader() override;

    FileReader(const FileReader &) = delete;
    auto operator=(const FileReader &) -> FileReader & = delete;
    FileReader(FileReader &&) = delete;
    auto operator=(FileReader &&) -> FileReader & = delete;

    auto read(void *buf, int32_t count, uint64_t offset) -> int32_t override;
    auto length() -> uint64_t override;

  private:
    int m_fd{-1};
};
