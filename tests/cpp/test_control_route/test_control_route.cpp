#include <gtest/gtest.h>

#include <string_view>

#include "sec_touch_web/control_route.h"

using esphome::sec_touch::control_route;
using esphome::sec_touch::ControlMethod;
using esphome::sec_touch::ControlRoute;

namespace {

constexpr std::string_view MARKER = "ui=esphome";

ControlRoute get(std::string_view uri, bool captive_portal_active = false) {
  return control_route(ControlMethod::METHOD_GET, uri, MARKER, captive_portal_active);
}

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
  EXPECT_EQ(control_route(ControlMethod::METHOD_GET, "/?stock=1", "stock=1", false), ControlRoute::ROUTE_NONE);
  EXPECT_EQ(control_route(ControlMethod::METHOD_GET, "/?ui=esphome", "stock=1", false), ControlRoute::ROUTE_PAGE);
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
  EXPECT_EQ(control_route(ControlMethod::METHOD_OTHER, "/", MARKER, false), ControlRoute::ROUTE_NONE);
}

int main(int argc, char **argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
