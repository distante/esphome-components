#include <gtest/gtest.h>

#include <string>
#include <string_view>

#include "sec_touch/protocol_ids.h"
#include "sec_touch_web/control_route.h"

using esphome::sec_touch::control_route;
using esphome::sec_touch::ControlRoute;
using esphome::sec_touch::FAN_LEVEL_IDS;
using esphome::sec_touch::HttpMethod;
using esphome::sec_touch::MODE_VALUE_CAP;
using esphome::sec_touch::mode_request_from;
using esphome::sec_touch::ModeRequestError;

namespace {

constexpr std::string_view MARKER = "ui=esphome";

ControlRoute get(std::string_view uri, bool captive_portal_active = false) {
  return control_route(HttpMethod::METHOD_GET, uri, MARKER, captive_portal_active);
}

ControlRoute post(std::string_view uri, bool captive_portal_active = false) {
  return control_route(HttpMethod::METHOD_POST, uri, MARKER, captive_portal_active);
}

std::string mode_uri(std::string_view query) { return "/sec_touch/mode?" + std::string(query); }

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
  EXPECT_EQ(get("/sec_touch/mode"), ControlRoute::ROUTE_NONE);
  EXPECT_EQ(get("/index.html"), ControlRoute::ROUTE_NONE);
  EXPECT_EQ(get(""), ControlRoute::ROUTE_NONE);
}

TEST(ControlRoute, OnlyAGetIsOurs) {
  EXPECT_EQ(control_route(HttpMethod::METHOD_OTHER, "/", MARKER, false), ControlRoute::ROUTE_NONE);
  EXPECT_EQ(post("/"), ControlRoute::ROUTE_NONE);
}

TEST(ControlRoute, APostToTheModePathIsAModeWrite) {
  EXPECT_EQ(post("/sec_touch/mode"), ControlRoute::ROUTE_MODE);
  EXPECT_EQ(post("/sec_touch/mode?fan_number=1&mode=Burst"), ControlRoute::ROUTE_MODE);
}

TEST(ControlRoute, AModeWriteIgnoresTheCaptivePortalAndTheStockUiQuery) {
  EXPECT_EQ(post("/sec_touch/mode?fan_number=1&mode=Burst", true), ControlRoute::ROUTE_MODE);
  EXPECT_EQ(post("/sec_touch/mode?ui=esphome"), ControlRoute::ROUTE_MODE);
}

TEST(ControlRoute, OnlyAPostIsAModeWrite) {
  EXPECT_EQ(control_route(HttpMethod::METHOD_OTHER, "/sec_touch/mode", MARKER, false), ControlRoute::ROUTE_NONE);
}

TEST(ControlRoute, OtherPostPathsAreNotOurs) {
  EXPECT_EQ(post("/sec_touch/mode/"), ControlRoute::ROUTE_NONE);
  EXPECT_EQ(post("/sec_touch/modes"), ControlRoute::ROUTE_NONE);
  EXPECT_EQ(post("/sec_touch"), ControlRoute::ROUTE_NONE);
  EXPECT_EQ(post("/fan/Pair 1/turn_on"), ControlRoute::ROUTE_NONE);
  EXPECT_EQ(post("/sniffer/probe"), ControlRoute::ROUTE_NONE);
}

TEST(ModeRequest, ReadsTheFanNumberAndTheModeAsSent) {
  const std::string uri = mode_uri("fan_number=2&mode=Automatic%20CO2");
  const auto request = mode_request_from(uri);
  EXPECT_EQ(request.error, ModeRequestError::MODE_REQUEST_OK);
  EXPECT_EQ(request.fan_number, 2);
  EXPECT_EQ(request.mode, "Automatic%20CO2");
}

TEST(ModeRequest, TheParametersMayComeInAnyOrder) {
  const std::string uri = mode_uri("mode=Burst&fan_number=1");
  const auto request = mode_request_from(uri);
  EXPECT_EQ(request.error, ModeRequestError::MODE_REQUEST_OK);
  EXPECT_EQ(request.fan_number, 1);
  EXPECT_EQ(request.mode, "Burst");
}

TEST(ModeRequest, EveryFanPairIsAFanNumber) {
  const std::string last = std::to_string(FAN_LEVEL_IDS.size());
  EXPECT_EQ(mode_request_from(mode_uri("fan_number=1&mode=Burst")).error, ModeRequestError::MODE_REQUEST_OK);
  const auto request = mode_request_from(mode_uri("fan_number=" + last + "&mode=Burst"));
  EXPECT_EQ(request.error, ModeRequestError::MODE_REQUEST_OK);
  EXPECT_EQ(request.fan_number, FAN_LEVEL_IDS.size());
}

TEST(ModeRequest, AFanNumberOutsideThePairsIsRefused) {
  const std::string past_last = std::to_string(FAN_LEVEL_IDS.size() + 1);
  for (const std::string &fan_number : {std::string("0"), past_last, std::string("x"), std::string(""),
                                        std::string("-1"), std::string("99999999999999999999")}) {
    EXPECT_EQ(mode_request_from(mode_uri("fan_number=" + fan_number + "&mode=Burst")).error,
              ModeRequestError::MODE_REQUEST_BAD_FAN_NUMBER)
        << fan_number;
  }
  EXPECT_EQ(mode_request_from(mode_uri("mode=Burst")).error, ModeRequestError::MODE_REQUEST_BAD_FAN_NUMBER);
  EXPECT_EQ(mode_request_from("/sec_touch/mode").error, ModeRequestError::MODE_REQUEST_BAD_FAN_NUMBER);
}

TEST(ModeRequest, AMissingEmptyOrOverlongModeIsRefused) {
  EXPECT_EQ(mode_request_from(mode_uri("fan_number=1")).error, ModeRequestError::MODE_REQUEST_BAD_MODE);
  EXPECT_EQ(mode_request_from(mode_uri("fan_number=1&mode=")).error, ModeRequestError::MODE_REQUEST_BAD_MODE);
  EXPECT_EQ(mode_request_from(mode_uri("fan_number=1&mode=" + std::string(MODE_VALUE_CAP + 1, 'a'))).error,
            ModeRequestError::MODE_REQUEST_BAD_MODE);
}

TEST(ModeRequest, AModeOfTheCapFits) {
  const std::string mode(MODE_VALUE_CAP, 'a');
  const std::string uri = mode_uri("fan_number=1&mode=" + mode);
  const auto request = mode_request_from(uri);
  EXPECT_EQ(request.error, ModeRequestError::MODE_REQUEST_OK);
  EXPECT_EQ(request.mode, mode);
}

int main(int argc, char **argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
