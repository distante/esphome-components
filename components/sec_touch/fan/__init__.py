import logging

from esphome.components import fan
import esphome.config_validation as cv
import esphome.codegen as cg
import esphome.final_validate as fv
from esphome.const import CONF_OUTPUT_ID
from .. import (
    CONF_FAN_NUMBER,
    CONF_FOLLOW_TIME_PROGRAM,
    DEFAULT_FOLLOW_TIME_PROGRAM,
    CONF_SEC_TOUCH_ID,
    FAN_PAIR_SCHEMA,
    sec_touch_ns,
    SECTouchComponent,
    FAN_LEVEL_IDS,
    FAN_LABEL_IDS,
    sec_touch_fans,
    live_state_id,
)

_LOGGER = logging.getLogger(__name__)

DEPENDENCIES = ["sec_touch"]

SecTouchFan = sec_touch_ns.class_("SecTouchFan", cg.Component, fan.Fan)

CONF_SPLIT_SPECIAL_MODES = "split_special_modes"
CONF_DEPRECATED_ELEVEN_SPEED_MODE = "deprecated_eleven_speed_mode"

# Formatted with the fan's fan_number.
ELEVEN_SPEED_MODE_DEPRECATED = (
    f"{CONF_FAN_NUMBER} {{fan_number}}: eleven-speed mode ({CONF_DEPRECATED_ELEVEN_SPEED_MODE}: true) is deprecated "
    "and will be removed in a later major version. Remove it to use split mode."
)
SPLIT_SPECIAL_MODES_REMOVED = (
    f"{CONF_SPLIT_SPECIAL_MODES} is removed: split mode is now the fan's default. "
    f"For the eleven-speed slider set {CONF_DEPRECATED_ELEVEN_SPEED_MODE}: true"
)


def _warn_eleven_speed_mode(config):
    if config[CONF_DEPRECATED_ELEVEN_SPEED_MODE]:
        _LOGGER.warning(ELEVEN_SPEED_MODE_DEPRECATED.format(fan_number=config[CONF_FAN_NUMBER]))
    return config


CONFIG_SCHEMA = cv.All(
    fan.fan_schema(SecTouchFan)
    .extend(
        {
            cv.GenerateID(CONF_OUTPUT_ID): cv.declare_id(SecTouchFan),
            cv.GenerateID(CONF_SEC_TOUCH_ID): cv.use_id(SECTouchComponent),
            cv.Optional(CONF_SPLIT_SPECIAL_MODES): cv.invalid(SPLIT_SPECIAL_MODES_REMOVED),
            cv.Optional(CONF_DEPRECATED_ELEVEN_SPEED_MODE, default=False): cv.boolean,
            cv.Optional(CONF_FOLLOW_TIME_PROGRAM, default=DEFAULT_FOLLOW_TIME_PROGRAM): cv.boolean,
        }
    )
    .extend(FAN_PAIR_SCHEMA)
    .extend(cv.COMPONENT_SCHEMA),
    _warn_eleven_speed_mode,
)


def _final_validate(config):
    fan_number = config[CONF_FAN_NUMBER]
    fans = sec_touch_fans(fv.full_config.get().get("fan"))
    if [fan[CONF_FAN_NUMBER] for fan in fans].count(fan_number) > 1:
        raise cv.Invalid(
            f"{CONF_FAN_NUMBER} {fan_number} is listed twice in fan",
            path=[CONF_FAN_NUMBER],
        )
    return config


FINAL_VALIDATE_SCHEMA = _final_validate


async def to_code(config):
    parent = await cg.get_variable(config[CONF_SEC_TOUCH_ID])
    fan_number = config[CONF_FAN_NUMBER]
    level_id = FAN_LEVEL_IDS[fan_number - 1]
    label_id = FAN_LABEL_IDS[fan_number - 1]

    var = cg.new_Pvariable(config[CONF_OUTPUT_ID], parent, level_id, label_id)
    cg.add(var.set_split_mode(not config[CONF_DEPRECATED_ELEVEN_SPEED_MODE]))
    cg.add(parent.register_fan(level_id, var))
    if config[CONF_FOLLOW_TIME_PROGRAM]:
        live_state = await cg.get_variable(live_state_id(fan_number))
        cg.add(var.follow_time_program(live_state))
    await cg.register_component(var, config)
    await fan.register_fan(var, config)
