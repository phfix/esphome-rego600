import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import text_sensor
from esphome.const import CONF_ID, CONF_TYPE
from .. import rego_ns, RegoInterfaceComponent, CONF_HUB_ID

DEPENDENCIES = ['rego600']

CONF_ROW = "row"

# last_error: the Rego's last error line (command 0x40): error code and time stamp.
RegoLastErrorTextSensor = rego_ns.class_("RegoLastErrorTextSensor", text_sensor.TextSensor, cg.PollingComponent)
# display: one of the four rows on the front panel display (command 0x20).
RegoDisplayTextSensor = rego_ns.class_("RegoDisplayTextSensor", text_sensor.TextSensor, cg.PollingComponent)

BASE_SCHEMA = cv.Schema({cv.GenerateID(CONF_HUB_ID): cv.use_id(RegoInterfaceComponent)})

CONFIG_SCHEMA = cv.typed_schema(
    {
        "last_error": text_sensor.text_sensor_schema(RegoLastErrorTextSensor)
        .extend(BASE_SCHEMA)
        .extend(cv.polling_component_schema('60s')),
        "display": text_sensor.text_sensor_schema(RegoDisplayTextSensor)
        .extend(BASE_SCHEMA)
        .extend({cv.Required(CONF_ROW): cv.int_range(min=1, max=4)})
        .extend(cv.polling_component_schema('60s')),
    },
    key=CONF_TYPE,
    default_type="last_error",
    lower=True,
)

async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await text_sensor.register_text_sensor(var, config)
    if config[CONF_TYPE] == "display":
        cg.add(var.set_rego_variable(config[CONF_ROW] - 1))
    paren = await cg.get_variable(config[CONF_HUB_ID])
    cg.add(var.register_hub(paren))
