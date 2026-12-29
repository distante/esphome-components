#include <gtest/gtest.h>

#include <cstdio>
#include <initializer_list>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "sec_touch/fan/fan_display.h"
#include "sec_touch/fan_level.h"
#include "sec_touch/protocol_ids.h"
#include "sec_touch_sniffer/sniffer_data.h"
#include "sec_touch_web/control_route.h"

using esphome::sec_touch::AUTOMATIC_CO2_NAME;
using esphome::sec_touch::BURST_LEVEL;
using esphome::sec_touch::BURST_NAME;
using esphome::sec_touch::CONTROL_MODE_FAN_NUMBER_KEY;
using esphome::sec_touch::CONTROL_MODE_MODE_KEY;
using esphome::sec_touch::CONTROL_MODE_PATH;
using esphome::sec_touch::control_route;
using esphome::sec_touch::ControlRoute;
using esphome::sec_touch::FAN_LEVEL_IDS;
using esphome::sec_touch::LEVEL_NAMES;
using esphome::sec_touch::LevelName;
using esphome::sec_touch::MAX_LEVEL;
using esphome::sec_touch::HttpMethod;
using esphome::sec_touch::MODE_TEXT_OFF;
using esphome::sec_touch::MODE_VALUE_CAP;
using esphome::sec_touch::mode_request_from;
using esphome::sec_touch::ModeRequestError;
using esphome::sec_touch::NORMAL_PRESET_NAME;
using esphome::sec_touch::SNIFFER_PROBE_PATH;

namespace {

constexpr std::string_view MARKER = "ui=esphome";

ControlRoute get(std::string_view uri, bool captive_portal_active = false) {
  return control_route(HttpMethod::METHOD_GET, uri, MARKER, captive_portal_active);
}

ControlRoute post(std::string_view uri, bool captive_portal_active = false) {
  return control_route(HttpMethod::METHOD_POST, uri, MARKER, captive_portal_active);
}

/// CONTROL_MODE_PATH with a query of `params`, each a key and its value, in the order given.
std::string mode_uri(std::initializer_list<std::pair<std::string_view, std::string>> params) {
  std::string uri = std::string(CONTROL_MODE_PATH) + "?";
  for (const auto &[key, value] : params) {
    uri += std::string(uri.back() == '?' ? "" : "&") + std::string(key) + "=" + value;
  }
  return uri;
}

/// `value` as the page sends it: encodeURIComponent keeps letters, digits and `-_.!~*'()`, and writes every other byte
/// as `%XX`.
std::string percent_encoded(std::string_view value) {
  constexpr std::string_view KEPT = "-_.!~*'()";
  std::string encoded;
  for (const char c : value) {
    if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
        KEPT.find(c) != std::string_view::npos) {
      encoded += c;
      continue;
    }
    char escape[4];
    std::snprintf(escape, sizeof(escape), "%%%02X", static_cast<unsigned char>(c));
    encoded += escape;
  }
  return encoded;
}

const std::string BURST = BURST_NAME;
const std::string AUTOMATIC_CO2_SENT = percent_encoded(AUTOMATIC_CO2_NAME);

}  // namespace

TEST(ControlRoute, OurPageAnswersTheRoot) { EXPECT_EQ(get("/"), ControlRoute::ROUTE_PAGE); }

TEST(ControlRoute, OurPageKeepsItsOwnQuery) {
  EXPECT_EQ(get("/?hide=2,5"), ControlRoute::ROUTE_PAGE);
  EXPECT_EQ(get("/?"), ControlRoute::ROUTE_PAGE);
}

TEST(ControlRoute, TheStockUiQueryLeavesTheRootToTheStockUi) {
  EXPECT_EQ(get("/?ui=esphome"), ControlRoute::ROUTE_NONE);
  EXPECT_EQ(get("/?hide=2&ui=esphome"), ControlRoute::ROUTE_NONE);
}

TEST(ControlRoute, AnotherValueOrABareKeyIsNoStockUiQuery) {
  EXPECT_EQ(get("/?ui=other"), ControlRoute::ROUTE_PAGE);
  EXPECT_EQ(get("/?ui=esphomex"), ControlRoute::ROUTE_PAGE);
  EXPECT_EQ(get("/?ui"), ControlRoute::ROUTE_PAGE);
  EXPECT_EQ(get("/?xui=esphome"), ControlRoute::ROUTE_PAGE);
}

TEST(ControlRoute, TheMarkerComesFromTheConfig) {
  EXPECT_EQ(control_route(HttpMethod::METHOD_GET, "/?stock=1", "stock=1", false), ControlRoute::ROUTE_NONE);
  EXPECT_EQ(control_route(HttpMethod::METHOD_GET, "/?ui=esphome", "stock=1", false), ControlRoute::ROUTE_PAGE);
}

TEST(ControlRoute, AnActiveCaptivePortalKeepsTheRoot) {
  EXPECT_EQ(get("/", true), ControlRoute::ROUTE_NONE);
  EXPECT_EQ(get("/?hide=2", true), ControlRoute::ROUTE_NONE);
}

TEST(ControlRoute, OtherPathsAreNotOurs) {
  EXPECT_EQ(get("/events"), ControlRoute::ROUTE_NONE);
  EXPECT_EQ(get("/fan/Pair 1"), ControlRoute::ROUTE_NONE);
  EXPECT_EQ(get("/sniffer"), ControlRoute::ROUTE_NONE);
  EXPECT_EQ(get(CONTROL_MODE_PATH), ControlRoute::ROUTE_NONE);
  EXPECT_EQ(get("/index.html"), ControlRoute::ROUTE_NONE);
  EXPECT_EQ(get(""), ControlRoute::ROUTE_NONE);
}

TEST(ControlRoute, OnlyAGetIsOurs) {
  EXPECT_EQ(control_route(HttpMethod::METHOD_OTHER, "/", MARKER, false), ControlRoute::ROUTE_NONE);
  EXPECT_EQ(post("/"), ControlRoute::ROUTE_NONE);
}

TEST(ControlRoute, APostToTheModePathIsAModeWrite) {
  EXPECT_EQ(post(CONTROL_MODE_PATH), ControlRoute::ROUTE_MODE);
  EXPECT_EQ(post(mode_uri({{CONTROL_MODE_FAN_NUMBER_KEY, "1"}, {CONTROL_MODE_MODE_KEY, BURST}})),
            ControlRoute::ROUTE_MODE);
}

TEST(ControlRoute, AModeWriteIgnoresTheCaptivePortalAndTheStockUiQuery) {
  EXPECT_EQ(post(mode_uri({{CONTROL_MODE_FAN_NUMBER_KEY, "1"}, {CONTROL_MODE_MODE_KEY, BURST}}), true),
            ControlRoute::ROUTE_MODE);
  EXPECT_EQ(post(std::string(CONTROL_MODE_PATH) + "?" + std::string(MARKER)), ControlRoute::ROUTE_MODE);
}

TEST(ControlRoute, OnlyAPostIsAModeWrite) {
  EXPECT_EQ(control_route(HttpMethod::METHOD_OTHER, CONTROL_MODE_PATH, MARKER, false), ControlRoute::ROUTE_NONE);
}

TEST(ControlRoute, OtherPostPathsAreNotOurs) {
  EXPECT_EQ(post(std::string(CONTROL_MODE_PATH) + "/"), ControlRoute::ROUTE_NONE);
  EXPECT_EQ(post(std::string(CONTROL_MODE_PATH) + "s"), ControlRoute::ROUTE_NONE);
  EXPECT_EQ(post("/sec_touch"), ControlRoute::ROUTE_NONE);
  EXPECT_EQ(post("/fan/Pair 1/turn_on"), ControlRoute::ROUTE_NONE);
  EXPECT_EQ(post(SNIFFER_PROBE_PATH), ControlRoute::ROUTE_NONE);
}

TEST(ModeRequest, ReadsTheFanNumberAndTheModeAsSent) {
  const std::string uri = mode_uri({{CONTROL_MODE_FAN_NUMBER_KEY, "2"}, {CONTROL_MODE_MODE_KEY, AUTOMATIC_CO2_SENT}});
  const auto request = mode_request_from(uri);
  EXPECT_EQ(request.error, ModeRequestError::MODE_REQUEST_OK);
  EXPECT_EQ(request.fan_number, 2);
  EXPECT_EQ(request.mode, AUTOMATIC_CO2_SENT);
}

TEST(ModeRequest, TheParametersMayComeInAnyOrder) {
  const std::string uri = mode_uri({{CONTROL_MODE_MODE_KEY, BURST}, {CONTROL_MODE_FAN_NUMBER_KEY, "1"}});
  const auto request = mode_request_from(uri);
  EXPECT_EQ(request.error, ModeRequestError::MODE_REQUEST_OK);
  EXPECT_EQ(request.fan_number, 1);
  EXPECT_EQ(request.mode, BURST);
}

TEST(ModeRequest, EveryFanPairIsAFanNumber) {
  const std::string last = std::to_string(FAN_LEVEL_IDS.size());
  EXPECT_EQ(mode_request_from(mode_uri({{CONTROL_MODE_FAN_NUMBER_KEY, "1"}, {CONTROL_MODE_MODE_KEY, BURST}})).error,
            ModeRequestError::MODE_REQUEST_OK);
  const auto request =
      mode_request_from(mode_uri({{CONTROL_MODE_FAN_NUMBER_KEY, last}, {CONTROL_MODE_MODE_KEY, BURST}}));
  EXPECT_EQ(request.error, ModeRequestError::MODE_REQUEST_OK);
  EXPECT_EQ(request.fan_number, FAN_LEVEL_IDS.size());
}

TEST(ModeRequest, AFanNumberOutsideThePairsIsRefused) {
  const std::string past_last = std::to_string(FAN_LEVEL_IDS.size() + 1);
  for (const std::string &fan_number : {std::string("0"), past_last, std::string("x"), std::string(""),
                                        std::string("-1"), std::string("99999999999999999999")}) {
    EXPECT_EQ(
        mode_request_from(mode_uri({{CONTROL_MODE_FAN_NUMBER_KEY, fan_number}, {CONTROL_MODE_MODE_KEY, BURST}})).error,
        ModeRequestError::MODE_REQUEST_BAD_FAN_NUMBER)
        << fan_number;
  }
  EXPECT_EQ(mode_request_from(mode_uri({{CONTROL_MODE_MODE_KEY, BURST}})).error,
            ModeRequestError::MODE_REQUEST_BAD_FAN_NUMBER);
  EXPECT_EQ(mode_request_from(CONTROL_MODE_PATH).error, ModeRequestError::MODE_REQUEST_BAD_FAN_NUMBER);
}

TEST(ModeRequest, AMissingEmptyOrOverlongModeIsRefused) {
  EXPECT_EQ(mode_request_from(mode_uri({{CONTROL_MODE_FAN_NUMBER_KEY, "1"}})).error,
            ModeRequestError::MODE_REQUEST_BAD_MODE);
  EXPECT_EQ(mode_request_from(mode_uri({{CONTROL_MODE_FAN_NUMBER_KEY, "1"}, {CONTROL_MODE_MODE_KEY, ""}})).error,
            ModeRequestError::MODE_REQUEST_BAD_MODE);
  EXPECT_EQ(mode_request_from(mode_uri({{CONTROL_MODE_FAN_NUMBER_KEY, "1"},
                                        {CONTROL_MODE_MODE_KEY, std::string(MODE_VALUE_CAP + 1, 'a')}}))
                .error,
            ModeRequestError::MODE_REQUEST_BAD_MODE);
}

TEST(ModeRequest, AModeOfTheCapFits) {
  const std::string mode(MODE_VALUE_CAP, 'a');
  const std::string uri = mode_uri({{CONTROL_MODE_FAN_NUMBER_KEY, "1"}, {CONTROL_MODE_MODE_KEY, mode}});
  const auto request = mode_request_from(uri);
  EXPECT_EQ(request.error, ModeRequestError::MODE_REQUEST_OK);
  EXPECT_EQ(request.mode, mode);
}

// The special presets are LEVEL_NAMES' entries from BURST_LEVEL to MAX_LEVEL; Normal spans several levels, so it has
// no entry there.
TEST(ModeRequest, EveryModeSelectOptionFitsTheCapAsSent) {
  std::vector<const char *> options = {MODE_TEXT_OFF, NORMAL_PRESET_NAME};
  for (const LevelName &level : LEVEL_NAMES) {
    if (level.level >= BURST_LEVEL && level.level <= MAX_LEVEL) {
      options.push_back(level.name);
    }
  }
  for (const char *option : options) {
    const std::string sent = percent_encoded(option);
    EXPECT_LE(sent.size(), MODE_VALUE_CAP) << sent;
    EXPECT_EQ(mode_request_from(mode_uri({{CONTROL_MODE_FAN_NUMBER_KEY, "1"}, {CONTROL_MODE_MODE_KEY, sent}})).error,
              ModeRequestError::MODE_REQUEST_OK)
        << sent;
  }
}

int main(int argc, char **argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
