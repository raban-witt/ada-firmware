#include <expected>
#include <type_traits>

#include <unity.h>

#include "controller/application.hpp"
#include "controller/radio.hpp"
#include "tests.hpp"

namespace {

esp_err_t init_result{ESP_OK};
unsigned init_calls{};

}  // namespace

// Test binaries link the real factory with this stand-in instead of radio.cpp.
esp_err_t controller::Radio::Initialize() noexcept {
  ++init_calls;
  return init_result;
}

namespace tests {
namespace {

using controller::Application;
using controller::Radio;
using protocol::SessionId;

static_assert(std::is_same_v<
              decltype(Radio::Create()), std::expected<Radio, esp_err_t>>);
static_assert(!std::is_default_constructible_v<Radio>);
static_assert(std::is_destructible_v<Radio>);
static_assert(!std::is_copy_constructible_v<Radio>);
static_assert(!std::is_copy_assignable_v<Radio>);
static_assert(!std::is_move_constructible_v<Radio>);
static_assert(!std::is_move_assignable_v<Radio>);

static_assert(std::is_constructible_v<Application, Radio&, SessionId>);
static_assert(!std::is_constructible_v<Application, Radio&&, SessionId>);
static_assert(!std::is_constructible_v<Application, SessionId>);

void TestRadioCreatedOncePerBoot() {
  auto radio{Radio::Create()};
  TEST_ASSERT_TRUE(radio.has_value());
  TEST_ASSERT_FALSE(radio->HasTarget(controller::Target::Single));
  TEST_ASSERT_FALSE(radio->HasTarget(controller::Target::All));

  const auto second{Radio::Create()};
  TEST_ASSERT_FALSE(second.has_value());
  TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_STATE, second.error());
  TEST_ASSERT_EQUAL_UINT32(1, init_calls);
}

void TestRadioFailureConsumesAttempt() {
  init_result = ESP_ERR_NO_MEM;
  const auto first{Radio::Create()};
  TEST_ASSERT_FALSE(first.has_value());
  TEST_ASSERT_EQUAL_INT(ESP_ERR_NO_MEM, first.error());

  const auto second{Radio::Create()};
  TEST_ASSERT_FALSE(second.has_value());
  TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_STATE, second.error());
  TEST_ASSERT_EQUAL_UINT32(1, init_calls);
}

}  // namespace

int RunControllerRadioTests(bool fail_initialization) {
  UNITY_BEGIN();
  if (fail_initialization) {
    RUN_TEST(TestRadioFailureConsumesAttempt);
  } else {
    RUN_TEST(TestRadioCreatedOncePerBoot);
  }
  return UNITY_END();
}

}  // namespace tests
