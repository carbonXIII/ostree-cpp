#pragma once

#include <string>
#include <cstdint>

#include <unistd.h>
#include <sys/stat.h>

using repo_stat_t = struct stat;
using repo_ino_t = decltype(repo_stat_t::st_ino);
using repo_mode_t = decltype(repo_stat_t::st_mode);

struct FileInfo {
  std::size_t ino;

  repo_mode_t mode;
  std::size_t size;

  uint32_t uid = 1000;
  uint32_t gid = 1000;

  std::string name;

  bool is_link() const { return (mode & S_IFMT) == S_IFLNK; }
  bool is_dir() const { return (mode & S_IFMT) == S_IFDIR; }
};
