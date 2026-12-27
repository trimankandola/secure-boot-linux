// Gives the driver behind /dev/triman-demo wrong input. Every case must end with an error code, never with a crash.
#include <fcntl.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <cerrno>
#include <cstdint>

#include <gtest/gtest.h>

#include <triman-demo.h>

namespace {

class Driver : public testing::Test {
 protected:
  void SetUp() override {
    ASSERT_GE(fd_ = open("/dev/triman-demo", O_RDONLY | O_NONBLOCK), 0);
    ASSERT_GE(writable_ = open("/dev/triman-demo", O_RDWR | O_NONBLOCK), 0);
  }
  void TearDown() override {
    close(fd_);
    close(writable_);
  }
  int fd_ = -1, writable_ = -1;
};

// Addresses that a program has no right to use
void* const kBadAddresses[] = {
    nullptr,
    reinterpret_cast<void*>(0x10),
    reinterpret_cast<void*>(0xffff800080000000),  // the kernel itself
    reinterpret_cast<void*>(~0UL),
};

#define EXPECT_ERROR(expected, call) \
  do {                               \
    errno = 0;                       \
    EXPECT_EQ((call), -1);           \
    EXPECT_EQ(errno, expected);      \
  } while (false)

TEST_F(Driver, ReadWithoutAnEventDoesNotBlockWhenAskedNotTo) {
  triman_demo_event event{};
  EXPECT_ERROR(EAGAIN, read(fd_, &event, sizeof(event)));
}

TEST_F(Driver, ReadIntoATooSmallBufferIsRefused) {
  char small[sizeof(triman_demo_event) - 1];
  EXPECT_ERROR(EINVAL, read(fd_, small, sizeof(small)));
  EXPECT_ERROR(EINVAL, read(fd_, small, 0));
}

TEST_F(Driver, CountIsNotWrittenToABadAddress) {
  for (void* address : kBadAddresses) EXPECT_ERROR(EFAULT, ioctl(fd_, TRIMAN_DEMO_GET_COUNT, address));
}

TEST_F(Driver, UnknownCommandsAreRefused) {
  EXPECT_ERROR(ENOTTY, ioctl(fd_, _IO(0xE6, 2)));
  EXPECT_ERROR(ENOTTY, ioctl(fd_, _IOR(0xE6, 0, std::uint64_t), nullptr));  // right number, wrong size
  EXPECT_ERROR(ENOTTY, ioctl(fd_, 0xffffffff));
}

TEST_F(Driver, ResetNeedsAFileOpenedForWriting) {
  EXPECT_ERROR(EPERM, ioctl(fd_, TRIMAN_DEMO_RESET));
  EXPECT_EQ(ioctl(writable_, TRIMAN_DEMO_RESET), 0);
}

TEST_F(Driver, WritingAndSeekingAreRefused) {
  EXPECT_ERROR(EINVAL, write(writable_, "x", 1));
  EXPECT_ERROR(ESPIPE, lseek(fd_, 0, SEEK_SET));
}

// Only with an interrupt: demo-wait-test --gtest_also_run_disabled_tests --gtest_filter=*Button*
TEST_F(Driver, DISABLED_ButtonEventIsNotWrittenToABadAddress) {
  ASSERT_EQ(fcntl(fd_, F_SETFL, 0), 0);  // wait for it
  EXPECT_ERROR(EFAULT, read(fd_, kBadAddresses[2], sizeof(triman_demo_event)));
}

}  // namespace
