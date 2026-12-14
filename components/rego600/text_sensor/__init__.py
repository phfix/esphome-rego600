import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import text_sensor
from esphome.const import CONF_ID
from .. import rego_ns, RegoInterfaceComponent, CONF_HUB_ID

DEPENDENCIES = ['rego600']

# Reads the Rego's last error line (command 0x40): error code and time stamp.
RegoLastErrorTextSensor = rego_ns.class_("RegoLastErrorTextSensor", text_sensor.TextSensor, cg.PollingComponent)
CONFIG_SCHEMA = text_sensor.text_sensor_schema(RegoLastErrorTextSensor).extend(
    {
        cv.GenerateID(): cv.declare_id(RegoLastErrorTextSensor),
        cv.GenerateID(CONF_HUB_ID): cv.use_id(RegoInterfaceComponent),
    }
).extend(cv.polling_component_schema('60s'))

async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await text_sensor.register_text_sensor(var, config)
    paren = await cg.get_variable(config[CONF_HUB_ID])
    cg.add(var.register_hub(paren))
