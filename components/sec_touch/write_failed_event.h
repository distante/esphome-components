#pragma once

// A fan pair's `write_failed` event entity. The files of this component's root are in every build, so this compiles
// only when the event platform is in the build.

#include "esphome/core/defines.h"

#ifdef USE_EVENT

#include "esphome/components/event/event.h"

#include "property_write.h"

namespace esphome {
namespace sec_touch {

/// A fan pair's `write_failed` event: its types are WRITE_FAILURE_NAMES. The pair's fan and time program fire it.
class WriteFailedEvent : public event::Event {
 public:
  WriteFailedEvent() { this->set_event_types_static(WRITE_FAILURE_NAMES.data(), WRITE_FAILURE_NAMES.size()); }
};

}  // namespace sec_touch
}  // namespace esphome

#endif
