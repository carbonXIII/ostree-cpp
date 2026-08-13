#include <ostree/ostree.hpp>

#include "fcntl.h"
#include <fmt/format.h>
#include <giomm/init.h>
#include <giomm/file.h>
#include <glibmm/variant.h>
#include <glibmm/vectorutils.h>
#include <giomm/fileinfo.h>

namespace ostree {
  Result<MutableCommit> MutableCommit::get(Repo* repo) {
    ErrorPtr err;
    if(!ostree_repo_prepare_transaction(repo->self, nullptr, nullptr, std::out_ptr(err)))
      return unexpected(err);

    return Result<MutableCommit> { std::in_place, repo, ostree_mutable_tree_new() };
  }

  Result<std::string> MutableCommit::write_file(FileInfo const& info, std::string_view content) {
    ObjectPtr<::OstreeMutableTree> parent;
    std::filesystem::path path = info.name;
    if(ErrorPtr err; !ostree_mutable_tree_ensure_parent_dirs(self, SplitPath(path), repo->default_dir_meta.c_str(), std::out_ptr(parent), std::out_ptr(err)))
      return unexpected(err);

    std::string csum = TRY(repo->write_file(info, content));

    if(ErrorPtr err; !ostree_mutable_tree_replace_file(parent, path.filename().c_str(), csum.c_str(), std::out_ptr(err)))
      return unexpected(err);

    did_write = true;

    return csum;
  }

  Result<std::string> MutableCommit::finish(std::string const& name, std::string const& message) {
    if(!did_write) return "(empty)";

    ErrorPtr err;
    Glib::RefPtr<Gio::File> root;
    if(GFile* _root; !ostree_repo_write_mtree(repo->self, self, &_root, nullptr, std::out_ptr(err))) {
      return unexpected(err);
    } else {
      root = Glib::wrap(_root);
    }

    if(char* _out = nullptr; !ostree_repo_write_commit(repo->self, nullptr, name.c_str(), message.c_str(), nullptr, (OstreeRepoFile*)root->gobj(), &_out, nullptr, std::out_ptr(err))) {
      return unexpected(err);
    } else {
      return std::string { _out };
    }
  }

  MutableCommit::~MutableCommit() {
    if(!repo) return;

    if(ErrorPtr err; !ostree_repo_commit_transaction(repo->self, nullptr, nullptr, std::out_ptr(err))) {
      fmt::println(stderr, "Failed to commit transaction: {}", (std::string)Glib::Error(err.get()).what());
    }
  }

  Result<std::string> Repo::write_symlink(FileInfo const& info, std::string_view target) {
    ErrorPtr err;

    std::string _target { target };
    if(const char* csum = ostree_repo_write_symlink(self,
                                                    nullptr, /* expected csum */
                                                    info.gid, info.uid,
                                                    nullptr, /* xattr */
                                                    _target.c_str(),
                                                    nullptr, std::out_ptr(err))) {
      return std::string { csum };
    } else {
      return unexpected(err);
    }
  }

  Result<std::string> Repo::write_regfile(FileInfo const& info, std::string_view content) {
    std::span<const uint8_t> _content { reinterpret_cast<const uint8_t*>(content.data()), content.size() };

    ErrorPtr err;
    if(const char* csum = ostree_repo_write_regfile_inline(self,
                                                           nullptr, /* expected csum */
                                                           info.uid, info.gid, info.mode,
                                                           nullptr, /* xattr */
                                                           _content.data(), _content.size(),
                                                           nullptr, std::out_ptr(err))) {
      return std::string { csum };
    } else {
      return unexpected(err);
    }
  }

  Result<std::string> Repo::write_file(FileInfo const& info, std::string_view content) {
    std::string csum;
    switch((info.mode & S_IFMT)) {
      case S_IFREG: return write_regfile(info, content);
      case S_IFLNK: return write_symlink(info, content);
      default: return std::unexpected("Unhandled file type");
    }
  }

  Result<std::string> Repo::write_directory(FileInfo const& info) {
    Gio::FileInfo f;
    f.set_attribute_uint32("unix::gid", info.uid);
    f.set_attribute_uint32("unix::uid", info.gid);
    f.set_attribute_uint32("unix::mode", info.mode);

    Glib::VariantBase meta { ostree_create_directory_metadata(f.gobj(), nullptr) };

    uint8_t* buf = nullptr;
    if(ErrorPtr err; !ostree_repo_write_metadata(self, OSTREE_OBJECT_TYPE_DIR_META, nullptr, meta.gobj(), &buf, nullptr, std::out_ptr(err)))
      return unexpected(err);

    std::string ret(OSTREE_SHA256_STRING_LEN + 1, '\0');
    ostree_checksum_inplace_from_bytes(buf, ret.data());
    return ret;
  }

  Result<Repo> Repo::get(std::filesystem::path const& path) {
    Gio::init();
    ObjectPtr<::OstreeRepo>::init(ostree_repo_get_type());
    ObjectPtr<::OstreeMutableTree>::init(ostree_mutable_tree_get_type());

    ErrorPtr err;
    auto repo = ObjectPtr<::OstreeRepo>{ ostree_repo_create_at(AT_FDCWD, path.c_str(), OSTREE_REPO_MODE_ARCHIVE, nullptr, nullptr, std::out_ptr(err)) };
    if(!repo) return unexpected(err);

    Repo self { std::move(repo) };
    self.default_dir_meta = TRY(self.write_directory(FileInfo { .mode = 0755 | S_IFDIR }));
    return std::move(self);
  }

  Result<FileDescriptor> Repo::get_fd(std::string_view csum, std::string_view type) {
    return get_fd(fmt::format("objects/{}/{}.{}", csum.substr(0, 2), csum.substr(2), type), O_RDONLY);
  }

  Result<FileDescriptor> Repo::get_fd(std::string const& path, int open_flags, mode_t mode) {
    int root = ostree_repo_get_dfd(self);
    int ret = openat(root, path.c_str(), open_flags, mode);
    if (ret < 0)
      return std::unexpected(fmt::format("openat failed {}", errno));
    return FileDescriptor{ret};
  }
}
