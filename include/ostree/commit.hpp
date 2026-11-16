#pragma once

#include "ostree.hpp"

namespace ostree {
  struct File;
  struct Directory;
  using directory_entry_t = std::variant<File, Directory, std::monostate>;

  struct CommitIter {
    using value_type = directory_entry_t;
    struct sentinel_type {};

    Repo* repo;
    std::optional<OstreeRepoCommitTraverseIter> _self;
    OstreeRepoCommitIterResult next = OSTREE_REPO_COMMIT_ITER_RESULT_ERROR;

    CommitIter(Repo* repo): repo(repo) { _self.emplace(); }
    CommitIter(CommitIter const&) = delete;
    CommitIter(CommitIter&& o): repo(std::exchange(o.repo, nullptr)), _self(std::exchange(o._self, std::nullopt)) {}

    OstreeRepoCommitTraverseIter* self() { return &_self.value(); }
    operator OstreeRepoCommitTraverseIter*() { return self(); }

    ~CommitIter() {
      if (!repo) return;
      ostree_repo_commit_traverse_iter_cleanup(self());
    }

    CommitIter& operator++() {
      next = ostree_repo_commit_traverse_iter_next(self(), nullptr, nullptr);
      return *this;
    }

    value_type operator*();
    void operator++(int) { ++*this; }
    bool operator==(sentinel_type const&) {
      return next == OSTREE_REPO_COMMIT_ITER_RESULT_END;
    }
    operator bool() {
      return next != OSTREE_REPO_COMMIT_ITER_RESULT_END;
    }
  };

  struct Directory {
    Repo* repo;
    std::string name;
    std::string csum;
    std::string meta_csum;

    ObjectPtr<::GVariant> _self;

    ::GVariant* self();

    CommitIter begin();
    CommitIter::sentinel_type end() { return {}; }

    std::optional<FileInfo> _info;
    Result<std::reference_wrapper<FileInfo const>> info();
  };

  struct File {
    Repo* repo;
    std::string name;
    std::string csum;

    std::optional<FileInfo> _info;
    Result<std::reference_wrapper<FileInfo const>> info();

    auto get_fd() const { return repo->get_fd(csum, "file"); }

    std::vector<std::byte> _content;
    Result<std::span<std::byte>> content();
  };

  struct Commit {
    Repo* repo;
    std::string csum;
    ObjectPtr<::GVariant> self;
    Glib::Variant<std::map<std::string, Glib::VariantBase>> meta;

    Commit(Repo* repo, std::string const& csum, ::GVariant* self):
      repo(repo), csum(csum), self(self) {}
    Commit(Commit const&) = delete;
    Commit(Commit&& o): repo(std::exchange(o.repo, nullptr)), csum(std::move(o.csum)), self(FORWARD(o.self)) {}

    static Result<Commit> get(Repo* repo, std::string const& csum);

    Result<File> get_file(std::string const& csum);

    template <typename T>
    Result<T> get_metadata(std::string const& key) {
      if (!meta) {
        auto _self = Glib::VariantBase::cast_dynamic<Glib::VariantContainerBase>(self.self.value());
        meta = Glib::VariantBase::cast_dynamic<decltype(meta)>(_self.get_child(0));
      }

      Glib::Variant<T> ret;
      if (!meta.lookup(key, ret))
        return std::unexpected("key lookup failed");

      return ret.get();
    }

    CommitIter begin();
    CommitIter::sentinel_type end() { return {}; }
  };
}
