#include <FileReader.hpp>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <exceptions.hpp>
#include <fcntl.h>
#include <string>
#include <sys/_types/_off_t.h>
#include <sys/fcntl.h>
#include <unistd.h>

FileReader::FileReader(const std::string &path)
    : m_fd(::open(path.c_str(), O_RDONLY)) {

    if (m_fd == -1) {
        throw file_not_found_error(path);
    }
}

FileReader::~FileReader() {
    if (m_fd != -1) {
        ::close(m_fd);
    }
}

auto FileReader::read(void *buf, int32_t count, uint64_t offset) -> int32_t {
    if (m_fd == -1) {
        return -1;
    }

    static_assert(sizeof(off_t) == 8, "off_t is too small");

    return static_cast<int32_t>(
        ::pread(m_fd, buf, count, static_cast<off_t>(offset)));
}

auto FileReader::length() -> uint64_t { return ::lseek(m_fd, 0, SEEK_END); }
