#include <matter_drivers.h>
#include <matter_interaction.h>
#include <bridge_dm_driver.h>
#include <matter_data_model_presets.h>
#include <lwip/sockets.h>
#include <wifi_conf.h>

#include <algorithm>

#include <app/ConcreteAttributePath.h>
#include <app/reporting/reporting.h>
#include <app/util/attribute-storage.h>

#include <app-common/zap-generated/attribute-type.h>
#include <app-common/zap-generated/attributes/Accessors.h>
#include <app-common/zap-generated/ids/Attributes.h>
#include <app-common/zap-generated/ids/Clusters.h>
#include <protocols/interaction_model/StatusCode.h>

#if defined(CONFIG_BT_MESH_DEVICE_MATTER) && CONFIG_BT_MESH_DEVICE_MATTER
#include <matter_blemesh_common.h>
#include <matter_blemesh_node_table.h>
#endif

using namespace ::chip;
using namespace ::chip::app;
using namespace ::chip::DeviceLayer;
using namespace ::chip::Platform;
using namespace ::chip::app::Clusters;
using chip::Protocols::InteractionModel::Status;

/*============================================================================*
 *                       Bridged Device Types
 *============================================================================*/
static const EmberAfDeviceType kBridgedOnOffDeviceTypes[] = {
    { DEVICE_TYPE_LO_ON_OFF_LIGHT, DEVICE_VERSION_DEFAULT },
    { DEVICE_TYPE_BRIDGED_NODE,    DEVICE_VERSION_DEFAULT },
};

/*============================================================================*
 *                       Mesh → Matter Mapping Table
 *============================================================================*/
struct MeshEndpointEntry {
    uint16_t               addr;
    MatterBridgedDeviceOnOff *dev;
    chip::EndpointId       endpointId;
};

static std::vector<MeshEndpointEntry> sMeshEndpointMap;

extern "C" uint16_t matter_blemesh_get_endpoint_id(uint16_t addr)
{
    for (auto &e : sMeshEndpointMap) {
        if (e.addr == addr) {
            return (uint16_t)e.endpointId;
        }
    }
    return 0xFFFF;
}

extern MatterBridge bridge;

/*============================================================================*
 *                       Reporting Helpers
 *============================================================================*/
namespace {

void CallReportingCallback(intptr_t closure)
{
    auto path = reinterpret_cast<app::ConcreteAttributePath *>(closure);
    MatterReportingAttributeChangeCallback(*path);
    Platform::Delete(path);
}

void ScheduleReportingCallback(MatterBridgeDevice *dev, ClusterId cluster, AttributeId attribute)
{
    auto *path = Platform::New<app::ConcreteAttributePath>(dev->GetEndpointId(), cluster, attribute);
    PlatformMgr().ScheduleWork(CallReportingCallback, reinterpret_cast<intptr_t>(path));
}

} // anonymous namespace

/*============================================================================*
 *                       Device Change Callbacks
 *============================================================================*/
void HandleDeviceStatusChanged(MatterBridgeDevice *dev, MatterBridgeDevice::Changed_t itemChangedMask)
{
    if (itemChangedMask & MatterBridgeDevice::kChanged_Reachable) {
        ScheduleReportingCallback(dev, BridgedDeviceBasicInformation::Id,
                                  BridgedDeviceBasicInformation::Attributes::Reachable::Id);
    }
    if (itemChangedMask & MatterBridgeDevice::kChanged_Name) {
        ScheduleReportingCallback(dev, BridgedDeviceBasicInformation::Id,
                                  BridgedDeviceBasicInformation::Attributes::NodeLabel::Id);
    }
}

void HandleDeviceOnOffStatusChanged(MatterBridgedDeviceOnOff *dev,
                                    MatterBridgedDeviceOnOff::Changed_t itemChangedMask)
{
    if (itemChangedMask & (MatterBridgedDeviceOnOff::kChanged_Reachable |
                           MatterBridgedDeviceOnOff::kChanged_Name      |
                           MatterBridgedDeviceOnOff::kChanged_Location)) {
        HandleDeviceStatusChanged(static_cast<MatterBridgeDevice *>(dev),
                                  (MatterBridgeDevice::Changed_t)itemChangedMask);
    }
    if (itemChangedMask & MatterBridgedDeviceOnOff::kChanged_OnOff) {
        ScheduleReportingCallback(dev, OnOff::Id, OnOff::Attributes::OnOff::Id);
    }
}

/*============================================================================*
 *                       Init
 *============================================================================*/
CHIP_ERROR matter_driver_bridge_light_init(void)
{
#if defined(CONFIG_BT_MESH_DEVICE_MATTER) && CONFIG_BT_MESH_DEVICE_MATTER
    matter_blemesh_node_table_init();
#endif
    return CHIP_NO_ERROR;
}

/*============================================================================*
 *                       Uplink Handler (Matter → Mesh)
 *============================================================================*/
void matter_driver_uplink_update_handler(AppEvent *aEvent)
{
    chip::app::ConcreteAttributePath path = aEvent->path;

    switch (path.mClusterId)
    {
    case Clusters::OnOff::Id:
        if (path.mAttributeId == Clusters::OnOff::Attributes::OnOff::Id) {
            for (auto &e : sMeshEndpointMap) {
                if (e.endpointId == path.mEndpointId) {
                    e.dev->Set(aEvent->value._u8, true);
                    matter_blemesh_onoff_set(e.addr, aEvent->value._u8);
                    break;
                }
            }
        }
        break;
    case Clusters::Identify::Id:
        break;
    default:
        break;
    }
}

/*============================================================================*
 *                       Downlink Handler (Mesh → Matter)
 *============================================================================*/
void matter_driver_downlink_update_handler(AppEvent *event)
{
    chip::DeviceLayer::PlatformMgr().LockChipStack();
    switch (event->Type)
    {
    default:
        break;
    }
    chip::DeviceLayer::PlatformMgr().UnlockChipStack();
}

/*============================================================================*
 *                       Downlink Report (Mesh → Matter)
 *============================================================================*/
struct MeshDownlinkReport {
    uint16_t addr;
    uint8_t  on_off;
};

static void MatterBridgeDownlinkReportHandler(intptr_t arg)
{
    auto *report = reinterpret_cast<MeshDownlinkReport *>(arg);
    for (auto &e : sMeshEndpointMap) {
        if (e.addr == report->addr) {
            e.dev->Set(report->on_off, true);
            ChipLogProgress(DeviceLayer, "[BRIDGE] Mesh 0x%04x -> Matter: %s",
                            report->addr, report->on_off ? "ON" : "OFF");
            break;
        }
    }
    Platform::Delete(report);
}

extern "C" void matter_blemesh_downlink_report(uint16_t src_addr, uint8_t on_off)
{
    MeshDownlinkReport *report = Platform::New<MeshDownlinkReport>();
    if (report == nullptr) {
        ChipLogError(DeviceLayer, "[BRIDGE] OOM for downlink report");
        return;
    }
    report->addr   = src_addr;
    report->on_off = on_off;
    PlatformMgr().ScheduleWork(MatterBridgeDownlinkReportHandler,
                               reinterpret_cast<intptr_t>(report));
}

/*============================================================================*
 *                       Customer Bridge Code
 *============================================================================*/
#if defined(CONFIG_BT_MESH_DEVICE_MATTER) && CONFIG_BT_MESH_DEVICE_MATTER

static void handle_mesh_inject(const MeshNodeEvent &evt)
{
    ChipLogProgress(DeviceLayer, "[BRIDGE] inject 0x%04x [%s] enter",
                    evt.node.addr, evt.node.name);

    /* Skip if already mapped */
    for (auto &e : sMeshEndpointMap) {
        if (e.addr == evt.node.addr) {
            ChipLogProgress(DeviceLayer, "[BRIDGE] mesh 0x%04x already mapped, skip",
                            evt.node.addr);
            return;
        }
    }

    EndpointConfig cfg;
    Presets::Endpoints::matter_dimmable_light_preset(&cfg);

    /* Drop LevelControl. */
    cfg.clusterConfigs.erase(
        std::remove_if(cfg.clusterConfigs.begin(), cfg.clusterConfigs.end(),
                       [](const ClusterConfig &c) { return c.clusterId == Clusters::LevelControl::Id; }),
        cfg.clusterConfigs.end());

    /* BridgedDeviceBasicInformation cluster is required for bridged endpoints */
    ClusterConfig bridgedBasicInfoCluster;
    Presets::Clusters::matter_cluster_bridged_device_basic_information_server(&bridgedBasicInfoCluster);
    cfg.clusterConfigs.push_back(bridgedBasicInfoCluster);

    MatterBridgedDeviceOnOff *dev = new MatterBridgedDeviceOnOff(evt.node.name, "Mesh");
    dev->SetReachable(true);
    dev->SetChangeCallback(&HandleDeviceOnOffStatusChanged);

    ChipLogProgress(DeviceLayer, "[BRIDGE] inject 0x%04x calling addBridgedEndpoint...",
                    evt.node.addr);
    chip::EndpointId epId = bridge.addBridgedEndpoint(
        cfg, Span<const EmberAfDeviceType>(kBridgedOnOffDeviceTypes));
    ChipLogProgress(DeviceLayer, "[BRIDGE] inject 0x%04x addBridgedEndpoint returned EP%u",
                    evt.node.addr, epId);
    dev->SetEndpointId(epId);

    {
        chip::DeviceLayer::PlatformMgr().LockChipStack();
        Clusters::BridgedDeviceBasicInformation::Attributes::NodeLabel::Set(
            epId, chip::CharSpan::fromCharString(evt.node.name));
        chip::DeviceLayer::PlatformMgr().UnlockChipStack();
    }

    sMeshEndpointMap.push_back({ evt.node.addr, dev, epId });
    ChipLogProgress(DeviceLayer, "[BRIDGE] mesh 0x%04x -> EP%u [%s]",
                    evt.node.addr, epId, evt.node.name);
}

static void handle_mesh_remove(const MeshNodeEvent &evt)
{
    ChipLogProgress(DeviceLayer, "[BRIDGE] remove 0x%04x enter, map size=%u",
                    evt.node.addr, (unsigned)sMeshEndpointMap.size());

    for (auto it = sMeshEndpointMap.begin(); it != sMeshEndpointMap.end(); ++it) {
        if (it->addr == evt.node.addr) {
            ChipLogProgress(DeviceLayer, "[BRIDGE] remove 0x%04x disabling EP%u...",
                            evt.node.addr, it->endpointId);
            bridge.removeBridgedEndpoint(it->endpointId);
            ChipLogProgress(DeviceLayer, "[BRIDGE] remove 0x%04x disabled EP%u, deleting dev...",
                            evt.node.addr, it->endpointId);
            delete it->dev;
            sMeshEndpointMap.erase(it);
            ChipLogProgress(DeviceLayer, "[BRIDGE] removed mesh 0x%04x", evt.node.addr);
            return;
        }
    }
    ChipLogProgress(DeviceLayer, "[BRIDGE] remove: 0x%04x not found", evt.node.addr);
}

void matter_customer_bridge_code(void *param)
{
    (void)param;
    MeshNodeEvent evt;
    uint32_t idle_timeouts = 0;

    ChipLogProgress(DeviceLayer, "[BRIDGE] customer bridge code started, waiting for mesh nodes");

    while (1) {
        if (matter_blemesh_node_receive(&evt, 5000) != 0) {
            /* 5s timeout.  The task stays alive as long as this tick keeps
             * firing - if it ever stops, the customer-bridge task has died
             * (hardfault / stack overflow), which is exactly what we suspect
             * happens after a delete.  Throttled to ~1/min to avoid spam. */
            if (++idle_timeouts >= 12) {
                idle_timeouts = 0;
                ChipLogProgress(DeviceLayer, "[BRIDGE] alive tick, map size=%u",
                                (unsigned)sMeshEndpointMap.size());
            }
            continue; /* timeout, nothing to do */
        }
        idle_timeouts = 0;
        ChipLogProgress(DeviceLayer, "[BRIDGE] evt type=%d addr=0x%04x",
                        evt.type, evt.node.addr);
        if (evt.type == MESH_NODE_EVT_INJECT) {
            handle_mesh_inject(evt);
        } else if (evt.type == MESH_NODE_EVT_REMOVE) {
            handle_mesh_remove(evt);
        }
    }
}

#else /* !CONFIG_BT_MESH_DEVICE_MATTER */

void matter_customer_bridge_code(void *param)
{
    (void)param;
    while (1) {
        vTaskDelay(500);
    }
}

#endif /* CONFIG_BT_MESH_DEVICE_MATTER */
