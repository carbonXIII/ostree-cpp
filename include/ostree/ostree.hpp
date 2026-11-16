#pragma once

#include <glibmm/error.h>
#include <glibmm/object.h>
#include <glibmm/wrap.h>
#include <glibmm/objectbase.h>
#include <giomm/fileinfo.h>
#include <giomm/inputstream.h>
#include <ostree.h>

#include <fmt/core.h>

#include <string>
#include <filesystem>
#include <expected>
#include <ranges>

#include "fileinfo.hpp"

#define FORWARD(x) std::forward<decltype(x)>(x)
#define TRY(x) ({ \
      auto __res = (x);                                 \
      if(!__res) return std::unexpected(__res.error()); \
      std::move(__res.value());                         \
    })

namespace ostree {
  static constexpr auto free_error = [](GError* err) { g_error_free(err); };
  using ErrorPtr = std::unique_ptr<GError, decltype(free_error)>;

  template <typename T> using Result = std::expected<T, std::string>;

  template <typename S>
  struct glib_container {
    using type = Glib::RefPtr<Glib::Object>;
    static auto from(S* self) { return Glib::wrap(reinterpret_cast<GObject*>(self)); }
  };

  template <>
  struct glib_container<::GVariant> {
    using type = std::optional<Glib::VariantBase>;
    static auto from(::GVariant* self) { return Glib::wrap(self); }
  };

  template <>
  struct glib_container<::GFileInfo> {
    using type = Glib::RefPtr<Gio::FileInfo>;
    static auto from(::GFileInfo* self) { return Glib::wrap(self); }
  };

  template <>
  struct glib_container<::GInputStream> {
    using type = Glib::RefPtr<Gio::InputStream>;
    static auto from(::GInputStream* self) { return Glib::wrap(self); }
  };

  template <typename T = GObject>
  struct ObjectPtr {
    struct obj: Glib::Object {
      obj(GObject* self): Object(self) {}
    };

    static void init(auto type) {
      Glib::wrap_register(type, [](GObject* self) -> Glib::ObjectBase* { return new obj(self); });
    }

    using pointer = T*;

    glib_container<T>::type self;

    ObjectPtr() = default;
    explicit ObjectPtr(T* self) { reset(self); }

    void reset(T* self) {
      if(self) this->self = glib_container<T>::from(self);
      else this->self.reset();
    }

    T* get() { return reinterpret_cast<T*>(self ? self->gobj() : nullptr); }
    operator T*() { return get(); }
    T& operator*() { return *get(); }
    T* operator->() { return get(); }
  };

  struct SplitPath {
    std::vector<std::string> v_str;
    std::vector<char*> v_ptr;
    GPtrArray arr;

    SplitPath(std::filesystem::path const& path)
      : v_str(std::ranges::to<std::vector<std::string>>(path | std::views::transform(&std::filesystem::path::c_str)))
    {
      v_ptr.reserve(v_str.size());
      for(auto& s: v_str) v_ptr.push_back(s.data());
    }

    operator GPtrArray*() {
      arr = { (void**)v_ptr.data(), (unsigned)v_ptr.size() };
      return &arr;
    }
  };

  auto unexpected(ErrorPtr const& err) { return std::unexpected(Glib::Error(err.get(), true).what()); }

  struct Repo;
  struct MutableCommit {
    Repo* repo;
    ObjectPtr<::OstreeMutableTree> self;
    bool did_write = false;

    MutableCommit(MutableCommit&& o): repo(std::exchange(o.repo, nullptr)), self(FORWARD(o.self)) {}
    MutableCommit(MutableCommit const&) = delete;
    MutableCommit(Repo* repo, ::OstreeMutableTree* self): repo(repo), self(self) {}

    static Result<MutableCommit> get(Repo* repo);

    Result<std::string> write_file(FileInfo const& info, std::string_view content);

    Result<std::string> finish(std::string const& name, std::string const& message);
    ~MutableCommit();
  };

  struct FileDescriptor {
    int fd = -1;

    operator bool() const { return fd != -1; }
    operator int() const { return fd; }
    int release() { return std::exchange(fd, -1); }

    FileDescriptor() = default;
    FileDescriptor(int fd): fd(fd) {}
    FileDescriptor(FileDescriptor const&) = delete;
    FileDescriptor(FileDescriptor&& o) : fd(o.release()) {}
    ~FileDescriptor() { if (fd >= 0) close(fd); }

    FileDescriptor& operator=(FileDescriptor&& o) {
      if (fd >= 0) close(fd); fd = o.release();
      return *this;
    }
  };

  struct Commit;
  struct Repo {
    Repo(Repo&& o) = default;
    Repo& operator=(Repo&& o) = default;
    Repo(Repo const&) = delete;
    Repo(ObjectPtr<::OstreeRepo>&& self) : self(FORWARD(self)) {}
    Repo() {}

    static Result<Repo> get(std::filesystem::path const& path);

    Result<MutableCommit> write_commit() { return MutableCommit::get(this); }

    Result<std::string> write_symlink(FileInfo const& info, std::string_view target);
    Result<std::string> write_regfile(FileInfo const& info, std::string_view content);
    Result<std::string> write_file(FileInfo const& info, std::string_view content);
    Result<std::string> write_directory(FileInfo const& info);

    Result<Commit> load_commit(std::string const& csum);

    int get_root_dfd() { return ostree_repo_get_dfd(self); }
    Result<FileDescriptor> get_fd(std::string_view csum, std::string_view type);
    Result<FileDescriptor> get_fd(std::string const& path, int open_flags, mode_t mode = 0755);

    ObjectPtr<::OstreeRepo> self;
    std::string default_dir_meta;
  };
}
