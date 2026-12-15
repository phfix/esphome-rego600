import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import sensor
from esphome.const import CONF_ID
from .. import rego_ns, RegoInterfaceComponent, CONF_HUB_ID, CONF_REGO_VARIABLE, CONF_VALUE_FACTOR, not_zero_or_small

DEPENDENCIES = ['rego600']

CONF_REGISTER_TYPE = "register_type"
CONF_VALUE_SIGNED = "value_signed"

# Register groups and their read command (see manicken/rego600_reverseEngineer):
# system 0x02 (RAM 0x12EC), front_panel 0x00 (0x09A6: keys, LEDs, clock,
# access level), timer 0x04 (0x1AEC: timers and counters), menu 0x06 (0x1B08).
REGISTER_TYPES = {
    "system": 0x02,
    "front_panel": 0x00,
    "timer": 0x04,
    "menu": 0x06,
}

RegoSensor = rego_ns.class_("RegoSensor", sensor.Sensor, cg.PollingComponent)
CONFIG_SCHEMA = sensor.sensor_schema(RegoSensor).extend(
    {
        cv.GenerateID(): cv.declare_id(RegoSensor),
        cv.GenerateID(CONF_HUB_ID): cv.use_id(RegoInterfaceComponent),
        cv.Required(CONF_REGO_VARIABLE): cv.hex_uint16_t,
        cv.Optional(CONF_REGISTER_TYPE, default="system"): cv.one_of(*REGISTER_TYPES, lower=True),
        cv.Optional(CONF_VALUE_SIGNED, default=True): cv.boolean,
        cv.Optional(CONF_VALUE_FACTOR, default=1.): cv.All(cv.float_, not_zero_or_small),
    }
).extend(cv.polling_component_schema('10s'))

async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await sensor.register_sensor(var, config)
    cg.add(var.set_rego_variable(int(config[CONF_REGO_VARIABLE])))
    cg.add(var.set_read_command(REGISTER_TYPES[config[CONF_REGISTER_TYPE]]))
    cg.add(var.set_value_signed(config[CONF_VALUE_SIGNED]))
    cg.add(var.set_value_factor(config[CONF_VALUE_FACTOR]))
    paren = await cg.get_variable(config[CONF_HUB_ID])
    cg.add(var.register_hub(paren))
