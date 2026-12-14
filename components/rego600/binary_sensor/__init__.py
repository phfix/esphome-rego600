import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import binary_sensor
from esphome.const import CONF_ID
from .. import rego_ns, RegoInterfaceComponent, CONF_HUB_ID, CONF_REGO_VARIABLE, CONF_PAYLOAD_TRUE  #, CONF_PAYLOAD_FALSE

DEPENDENCIES = ['rego600']

CONF_FRONT_PANEL_LED = "front_panel_led"

# Front panel LEDs (Rego 600-635), read with command 0x00.
# From BlueAndi/IVTRego6xxControl.
FRONT_PANEL_LEDS = {
    "power": 0x0012,
    "pump": 0x0013,
    "heating": 0x0014,
    "boiler": 0x0015,
    "alarm": 0x0016,
}

RegoBinarySensor = rego_ns.class_("RegoBinarySensor", binary_sensor.BinarySensor, cg.PollingComponent)
CONFIG_SCHEMA = cv.All(
    binary_sensor.binary_sensor_schema(RegoBinarySensor).extend(
        {
            cv.GenerateID(): cv.declare_id(RegoBinarySensor),
            cv.GenerateID(CONF_HUB_ID): cv.use_id(RegoInterfaceComponent),
            # Either a system register compared with payload_true ...
            cv.Optional(CONF_REGO_VARIABLE): cv.hex_uint16_t,
            cv.Optional(CONF_PAYLOAD_TRUE, default=1): cv.hex_uint16_t,
            # ... or a front panel LED (on when non-zero)
            cv.Optional(CONF_FRONT_PANEL_LED): cv.one_of(*FRONT_PANEL_LEDS, lower=True),
            # cv.Optional(CONF_PAYLOAD_FALSE, default=0): cv.hex_uint16_t,
        }
    ).extend(cv.polling_component_schema('10s')),
    cv.has_exactly_one_key(CONF_REGO_VARIABLE, CONF_FRONT_PANEL_LED),
)

async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await binary_sensor.register_binary_sensor(var, config)
    if CONF_FRONT_PANEL_LED in config:
        cg.add(var.set_rego_variable(FRONT_PANEL_LEDS[config[CONF_FRONT_PANEL_LED]]))
        cg.add(var.set_front_panel(True))
    else:
        cg.add(var.set_rego_variable(int(config[CONF_REGO_VARIABLE])))
        cg.add(var.set_payload_true(int(config[CONF_PAYLOAD_TRUE])))
    # cg.add(var.set_payload_false(int(config[CONF_PAYLOAD_FALSE])))
    paren = await cg.get_variable(config[CONF_HUB_ID])
    cg.add(var.register_hub(paren))
