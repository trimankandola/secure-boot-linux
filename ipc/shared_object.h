// One object of type T in POSIX shared memory. One process creates it, another one opens it.
#pragma once

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <new>
#include <stdexcept>
#include <string>
#include <system_error>
#include <thread>
#include <type_traits>
#include <utility>

template <typename T>
class SharedObject {
  static_assert(std::is_trivially_destructible_v<T>, "nobody would know when to destroy it");

 public:
  // Fails if the name is in use. The creator removes the name again when it is done.
  static SharedObject create(const std::string& name) {
    const int fd = shm_open(name.c_str(), O_CREAT | O_EXCL | O_RDWR, 0600);
    if (fd < 0) fail("cannot create " + name);
    SharedObject shared(name, /*owner=*/true);
    if (ftruncate(fd, sizeof(Block)) != 0) fail_and_close(fd, "cannot size " + name);
    shared.map(fd);  // new shared memory is all zeros, so "ready" starts as 0
    new (&shared.block_->object) T;
    shared.block_->ready.store(1, std::memory_order_release);
    return shared;
  }

  // Waits until the creator has finished.
  static SharedObject open(const std::string& name, std::chrono::milliseconds timeout) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (true) {
      const int fd = shm_open(name.c_str(), O_RDWR, 0);
      if (fd < 0 && errno != ENOENT) fail("cannot open " + name);
      if (fd >= 0) {
        struct stat info {};
        if (fstat(fd, &info) != 0) fail_and_close(fd, "cannot read the size of " + name);
        if (info.st_size == sizeof(Block)) {
          SharedObject shared(name, /*owner=*/false);
          shared.map(fd);
          if (shared.block_->ready.load(std::memory_order_acquire) == 1) return shared;
        } else {
          close(fd);
          if (info.st_size != 0) throw std::runtime_error(name + " has another layout");
        }
      }
      if (std::chrono::steady_clock::now() > deadline) throw std::runtime_error(name + ": nobody created it");
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
  }

  SharedObject(SharedObject&& other) noexcept
      : name_(std::move(other.name_)),
        owner_(std::exchange(other.owner_, false)),
        block_(std::exchange(other.block_, nullptr)) {}
  SharedObject& operator=(SharedObject&&) = delete;

  ~SharedObject() {
    if (block_) munmap(block_, sizeof(Block));
    if (owner_) shm_unlink(name_.c_str());
  }

  T& operator*() { return block_->object; }
  T* operator->() { return &block_->object; }

 private:
  struct Block {
    std::atomic<std::uint32_t> ready;
    T object;
  };

  SharedObject(std::string name, bool owner) : name_(std::move(name)), owner_(owner) {}

  void map(int fd) {
    void* memory = mmap(nullptr, sizeof(Block), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (memory == MAP_FAILED) fail_and_close(fd, "cannot map " + name_);
    close(fd);  // the mapping stays
    block_ = static_cast<Block*>(memory);
  }

  [[noreturn]] static void fail(const std::string& what) {
    throw std::system_error(errno, std::generic_category(), what);
  }
  [[noreturn]] static void fail_and_close(int fd, const std::string& what) {
    const int error = errno;
    close(fd);
    errno = error;
    fail(what);
  }

  std::string name_;
  bool owner_;
  Block* block_ = nullptr;
};
