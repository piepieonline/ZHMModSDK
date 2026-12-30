#pragma once

#include <expected>
#include <string>
#include <cstdint>
#include <functional>
#include <unordered_map>
#include <optional>
#include <vector>

#include "EntityTreeNode.h"

#include "uwebsockets/App.h"
#include <Glacier/ZMath.h>
#include <Glacier/ZResourceID.h>
#include <Glacier/ZEntity.h>

#include <simdjson.h>

#include "ClientUi.h"

struct EntitySelector {
    uint64_t EntityId;
    std::optional<ZRuntimeResourceID> TbluHash;
    std::optional<std::string> PrimHash;
    std::optional<std::string> ExposedEntity;
};

struct SubEntityProperty {
    uint32_t PropertyId;
    std::string Type;
    std::string DataJson;
    bool PostInit = false;

    // Resource properties hold real resource ids, which become TEMP reference indices.
    std::optional<std::vector<ZRuntimeResourceID>> Resources;
    bool IsArray = false;

    // ZResourceID holds a resource path instead of a reference index.
    bool IsResourcePath = false;
};

struct SubEntityReference {
    uint32_t PropertyId;
    std::vector<std::optional<EntitySelector>> Targets;
    bool IsArray = false;
};

struct SubEntityToCreate {
    uint64_t EntityId;
    std::optional<ZRuntimeResourceID> OwnerTblu;
    EntitySelector Parent;
    std::string Name;
    ZRuntimeResourceID Factory;
    ZRuntimeResourceID Blueprint;
    std::vector<SubEntityProperty> Properties;
    std::vector<SubEntityReference> References;
};

class EditorServer {
public:
    struct SocketUserData {
        std::string ClientId;
        std::string Identifier;
    };

    using WebSocket = uWS::WebSocket<false, true, SocketUserData>;

    EditorServer();
    ~EditorServer();

    void OnEntitySelected(ZEntityRef p_Entity, std::optional<std::string> p_ByClient);
    void OnEntityTransformChanged(ZEntityRef p_Entity, std::optional<std::string> p_ByClient);
    void OnEntityNameChanged(
        ZEntityRef p_Entity, const std::string& p_Name, std::optional<std::string> p_ByClient
    );
    void OnEntityPropertySet(ZEntityRef p_Entity, uint32_t p_PropertyId, std::optional<std::string> p_ByClient);
    void OnEntitySpawned(ZEntityRef p_Entity, std::optional<std::string> p_ByClient);
    void OnEntityDestroying(
        uint64_t p_EntityId, std::optional<ZRuntimeResourceID> p_OwnerTblu, std::optional<std::string> p_ByClient
    );
    void OnSceneLoading(const std::string& p_Scene, const std::vector<std::string>& p_Bricks);
    void OnSceneClearing(bool p_FullyUnloadScene);
    void OnEntityTreeRebuilt();
    void OnActionRequested(
        const char* p_Action, ZEntityRef p_Entity, const std::string& p_Name, ZEntityRef p_Reference
    );

    // The client to ask where to save an asset that the user spawns, unless saving is paused.
    std::optional<std::string> GetSpawnSavingClient();
    void OnAssetDropped(
        const std::string& p_ClientId, ZRuntimeResourceID p_ResourceId, const std::string& p_Path,
        const std::string& p_Name, SVector3 p_Position
    );

    // Returns false when the client that added the undo entry has disconnected.
    bool OnClientHistoryStep(const std::string& p_ClientId, const std::string& p_EntryId, bool p_IsUndo);

    // The blueprint an entity is reported to belong to.
    static std::optional<ZRuntimeResourceID> GetEntityTblu(ZEntityRef p_Entity);
    bool IsBrickOpen(ZRuntimeResourceID p_Tblu);
    bool HasOpenBricks();
    std::vector<ClientBricks> GetClientBricks();

    bool IsSavingPaused() const { return m_IsSavingPaused; }
    void SetSavingPaused(bool p_IsPaused);

    std::deque<ClientMessage> GetClientMessages();
    std::optional<ClientConfirmation> GetClientConfirmation();
    void AnswerConfirmation(const ClientConfirmation& p_Confirmation, bool p_IsConfirmed);

    static void SetEnabled(bool p_Enabled);
    static bool GetEnabled();

private:
    void OnMessage(WebSocket* p_Socket, std::string_view p_Message) noexcept(false);
    void QueueRequest(const std::string& p_ClientId, std::optional<int64_t> p_MessageId, std::function<void()> p_Request);
    void DeferToClient(const std::string& p_ClientId, std::function<void(WebSocket*)> p_Send);
    void SendToClient(const std::string& p_ClientId, std::string p_Message);

    void SetOpenBricks(WebSocket* p_Socket, simdjson::ondemand::array p_Bricks, bool p_SavesSpawnedAssets);
    std::string MakeSavingChangedEvent() const;
    void SendToBrickClients(const std::string& p_Event);
    void AddClientMessage(ClientMessage p_Message);
    void ForgetClient(const std::string& p_ClientId);

    static void SendWelcome(WebSocket* p_Socket);
    void SendHitmanEntity(const std::string& p_ClientId, std::optional<int64_t> p_MessageId);
    void SendCameraEntity(const std::string& p_ClientId, std::optional<int64_t> p_MessageId);
    void SendError(const std::string& p_ClientId, std::string p_Message, std::optional<int64_t> p_MessageId);
    void SendEntityList(
        const std::string& p_ClientId, std::shared_ptr<EntityTreeNode> p_Tree, std::optional<int64_t> p_MessageId
    );
    void SendEntityDetails(const std::string& p_ClientId, ZEntityRef p_Entity, std::optional<int64_t> p_MessageId);
    static void WriteEntityDetails(std::ostream& p_Stream, ZEntityRef p_Entity);
    static void WriteVector3(std::ostream& p_Stream, double p_X, double p_Y, double p_Z);
    static void WriteRotation(std::ostream& p_Stream, double p_Yaw, double p_Pitch, double p_Roll);
    static void WriteQuat(std::ostream& p_Stream, double p_x, double p_y, double p_z, double p_w);
    static void WriteTransform(std::ostream& p_Stream, SMatrix p_Transform);
    static void WritePropertyName(std::ostream& p_Stream, SPropertyData* p_Property);
    static void WriteProperty(std::ostream& p_Stream, ZEntityRef p_Entity, SPropertyData* p_Property);
    static void WriteEntityRefSelector(std::ostream& p_Stream, ZEntityRef p_Entity);
    static void WriteEntityRefSelectorFields(std::ostream& p_Stream, ZEntityRef p_Entity);
    static void WriteEntityReference(std::ostream& p_Stream, ZEntityRef p_Entity);

public:
    static EntitySelector ReadEntitySelector(simdjson::ondemand::value p_Selector);
    static std::vector<EntitySelector> ReadPrimEntitySelectors(simdjson::ondemand::array p_Selector);
    static SVector3 ReadVector3(simdjson::ondemand::value p_Vector);
    static EulerAngles ReadRotation(simdjson::ondemand::value p_Rotation);
    static SMatrix ReadTransform(simdjson::ondemand::value p_Transform);
    static ZRuntimeResourceID ReadResourceId(simdjson::ondemand::value p_ResourceId);
    static uint64_t ReadEntityId(simdjson::ondemand::value p_EntityId);
    static uint32_t ReadPropertyId(std::string_view p_Name);
    static uint32_t ReadPropertyId(simdjson::ondemand::value p_Id);
    static std::vector<SubEntityToCreate> ReadSubEntitiesToCreate(simdjson::ondemand::array p_Entities);

private:
    void PublishEvent(
        std::string p_Event, std::optional<std::string> p_IgnoreClient, bool p_IgnoreBrickClients = false
    );

private:
    uint64_t m_LastClientId = 0;
    uWS::App* m_App;
    uWS::Loop* m_Loop;
    // Only used on the server thread.
    std::unordered_map<std::string, WebSocket*> m_Sockets;

    std::atomic<bool> m_IsSavingPaused = false;
    std::mutex m_ClientUiMutex;
    std::map<std::string, ClientBricks> m_ClientBricks;
    std::deque<ClientMessage> m_ClientMessages;
    std::deque<ClientConfirmation> m_ClientConfirmations;

    // Last, so the thread is joined before the members it uses are destroyed.
    std::jthread m_ServerThread;
    static std::atomic<bool> m_Enabled;
};
