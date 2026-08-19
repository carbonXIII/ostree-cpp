#include <ostree/commit.hpp>

#include <fmt/format.h>

namespace ostree {
  CommitIter::value_type CommitIter::operator*() {
    char* out_name {};
    char* out_csum {};
    char* out_meta {};

    if (!next) ++*this;

    switch (next) {
      case OSTREE_REPO_COMMIT_ITER_RESULT_FILE: {
        ostree_repo_commit_traverse_iter_get_file(self(), &out_name, &out_csum);
        return value_type { std::in_place_type<File>, repo, std::string(out_name), std::string(out_csum) };
      }
      case OSTREE_REPO_COMMIT_ITER_RESULT_DIR:
        ostree_repo_commit_traverse_iter_get_dir(self(), &out_name, &out_csum, &out_meta);
        return value_type { std::in_place_type<Directory>, repo,
          out_name ? std::string(out_name) : ".",
          std::string(out_csum), std::string(out_meta) };
      default:
        return std::monostate{};
    }
  }

  ::GVariant* Directory::self() {
    if (!_self)
      ostree_repo_load_variant(repo->self, OSTREE_OBJECT_TYPE_DIR_TREE, csum.c_str(), std::out_ptr(_self), nullptr);
    return _self;
  }

  CommitIter Directory::begin() {
    CommitIter ret(repo);
    ostree_repo_commit_traverse_iter_init_dirtree(ret, repo->self, self(), OSTREE_REPO_COMMIT_TRAVERSE_FLAG_NONE, nullptr);
    return ret;
  }

  static Result<std::pair<FileInfo, std::string>> to_fileinfo(std::string const& name, Gio::FileInfo const* info) {
    FileInfo ret;
    ret.size = info->get_size();
    ret.name = name;
    ret.mode = info->get_attribute_uint32("unix::mode");

    if (ret.is_link()) {
      std::string link = info->get_attribute_as_string("standard::symlink-target");
      return std::pair { ret, link };
    }

    // TODO: uid/gid/xattr
    return std::pair { ret, std::string{} };
  }

  constexpr auto from_big_endian(auto x) {
    if constexpr(std::endian::native == std::endian::little)
      return std::byteswap(x);
    return x;
  }

  static Result<FileInfo> to_fileinfo(std::string const& name, Glib::VariantBase const& meta) {
    FileInfo ret;

    using string_t = std::vector<guchar>;
    using T = Glib::Variant<std::tuple<uint32_t, uint32_t, uint32_t, std::vector<std::tuple<string_t, string_t>>>>;
    if(!meta.is_of_type(T::variant_type())) {
      return std::unexpected(fmt::format("Unexpected dirmeta variant type: got {}, expected {}",
                                         meta.get_type_string(),
                                         T::variant_type().get_string()));
    }

    auto [uid, gid, mode, xattr] = Glib::VariantBase::cast_dynamic<T>(meta).get();

    ret.name = name;
    ret.mode = from_big_endian(mode);
    return ret;
  }

  Result<std::reference_wrapper<FileInfo const>> File::info() {
    if (!_info) {
      ObjectPtr<::GFileInfo> ginfo;
      if(ErrorPtr err; !ostree_repo_load_file(repo->self, csum.c_str(), nullptr, std::out_ptr(ginfo), nullptr, nullptr, std::out_ptr(err)))
        return unexpected(err);

      auto [info, link] = TRY(to_fileinfo(name, ginfo.self.get()));

      _info.emplace(info);
      if (link.size()) {
        _info->size = link.size();
        _content.resize(link.size());
        memcpy(_content.data(), link.data(), link.size());
      }
    }

    return *_info;
  }

  Result<std::span<std::byte>> File::content() {
    size_t size;
    if (auto _info = info(); _info.has_value()) {
      size = _info.value().get().size;
    } else {
      return std::unexpected(std::move(_info.error()));
    }

    if (_content.size() < size) {
      _content.resize(size);

      ObjectPtr<::GInputStream> gistream;
      if(ErrorPtr err; !ostree_repo_load_file(repo->self, csum.c_str(), std::out_ptr(gistream), nullptr, nullptr, nullptr, std::out_ptr(err)))
        return unexpected(err);

      gsize got;
      if(!gistream.self->read_all(_content.data(), _content.size(), got, {}) || got != size) {
        _content.clear();
        return std::unexpected("Failed to read input stream");
      }
    }

    return std::span{ _content.data(), _content.size() };
  }

  Result<std::reference_wrapper<FileInfo const>> Directory::info() {
    if (!_info) {
      ObjectPtr<::GVariant> gmeta;
      if(ErrorPtr err; !ostree_repo_load_variant(repo->self, OSTREE_OBJECT_TYPE_DIR_META, meta_csum.c_str(), std::out_ptr(gmeta), std::out_ptr(err)))
        return unexpected(err);
      _info.emplace(TRY(to_fileinfo(name, gmeta.self.value())));
    }

    return *_info;
  }

  Result<File> Commit::get_file(std::string const& csum) {
    return File(repo, {}, csum);
  }

  CommitIter Commit::begin() {
    CommitIter ret(repo);
    ostree_repo_commit_traverse_iter_init_commit(ret, repo->self, self, OSTREE_REPO_COMMIT_TRAVERSE_FLAG_NONE, nullptr);
    return ret;
  }

  Result<Commit> Commit::get(Repo* repo, std::string const& csum) {
    // ObjectPtr<::GVariant> ret;
    ::GVariant* ret;
    if(ErrorPtr err; !ostree_repo_load_commit(repo->self, csum.c_str(), &ret, nullptr, std::out_ptr(err)))
      return unexpected(err);

    return Result<Commit> { std::in_place, repo, csum, ret };
  }

  Result<Commit> Repo::load_commit(std::string const& csum) {
    return Commit::get(this, csum);
  }
}
