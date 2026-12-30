// Common types.
type HexDigit = '0' | '1' | '2' | '3' | '4' | '5' | '6' |
    '7' | '8' | '9' | 'A' | 'B' | 'C' | 'D' |
    'E' | 'F' | 'a' | 'b' | 'c' | 'd' | 'e' |
    'f';

type NullByte = '00';
type HexByte = string; // `${HexDigit}${HexDigit}`

// The TS compiler cannot handle the union cases below when HexByte is defined
// correctly, so we are forced to use a string instead until better pattern
// matching support is added.

type HexInt16 = `${HexByte}${HexByte}`;
type HexInt32 = `${HexInt16}${HexInt16}`;
type HexInt56 = `${HexByte}${HexInt16}${HexInt32}`;
type HexInt64 = `${HexInt32}${HexInt32}`;

// 64-bit integer encoded as a hex string.
type EntityId = HexInt64;

// 56-bit integer represented in 64-bits, and encoded as a hex string.
// This means that this always starts with 00.
// e.g. 00AEAFEE252AE850
type ResourceId = `${NullByte}${HexInt56}`;

interface Vec3 {
    x: number;
    y: number;
    z: number;
}

// Rotation in radians.
interface Rotation {
    yaw: number;
    pitch: number;
    roll: number;
}

interface Transform {
    position: Vec3;
    rotation: Rotation;
    scale: Vec3;
}

interface PropertyValue {
    // The type of the property value.
    type: string;

    // The data of the property, as it would appear in RT JSON. Entity references are instead EntityReference objects,
    // or null
    data: unknown;
}

interface GameEntity {
    id: EntityId;
    source: "game";
    tblu: ResourceId;
}

interface EditorEntity {
    id: EntityId;
    source: "editor";
}

// Rules used to select either an entity spawned by the game or by the editor.
// When `source` is set to "game" and `tblu` is defined and set to a blueprint (TBLU) resource id / hash,
// the entity will be looked up based on the provided `id` in the collection of entities
// spawned by the game based on that blueprint.
// Otherwise, the entity will be looked up
// in the collection of entities spawned by the editor at runtime.
// `exposedEntity` selects the entity that the selected entity exposes under that name instead.
type EntitySelector = (GameEntity | EditorEntity) & { exposedEntity?: string };

type ExposedEntity = EntitySelector & { exposedEntity: string };

// An entity that a property points to. `exposedAs` lists the entities containing it that expose it on its own,
// innermost first, because a brick can only refer to an entity inside a template that way.
type EntityReference = EntitySelector & { exposedAs?: ExposedEntity[] };


interface EntityBaseData {
    name?: string;
    type: string;
}

type GameEntityBaseDetails = GameEntity & EntityBaseData;
type EditorEntityBaseDetails = EditorEntity & EntityBaseData;
type EntityBaseDetails = GameEntityBaseDetails | EditorEntityBaseDetails;

// For properties with unknown names, their name will be formatted as such:
// ~id
// where `id` is a 16-character hexadecimal representation of the property id, which
// is the CRC32 hash of the property name.
type UnknownPropertyName = `~${HexInt32}`;
type PropertyName = string | UnknownPropertyName;

interface EntityData extends EntityBaseData {
    parent?: EntitySelector;
    transform?: Transform;
    relativeTransform?: Transform;

    // The room this entity's position is in, which can differ from the room it belongs to.
    room?: EntitySelector;

    // The path of the asset (`[assembly:...].pc_entitytype`) this entity was spawned from, if the user
    // spawned it with the asset browser. Entities inside it don't have this.
    spawnedAsset?: string;

    // `true` for a moment after spawning, while the editor holds the entity's physics by making it kinematic.
    // Its own `m_bKinematic` is false then, whatever `properties` says.
    physicsFrozen: boolean;

    properties: Record<PropertyName, PropertyValue>;
    interfaces: string[];
}

// An entity reference property value in a sub-entity to create.
type SubEntityReferenceValue =
    { type: 'SEntityTemplateReference'; data: EntitySelector | null }
    | { type: 'TArray<SEntityTemplateReference>'; data: (EntitySelector | null)[] };

type SubEntityPropertyValue = (PropertyValue | SubEntityReferenceValue) & {
    postInit?: boolean;
};

interface SubEntityToCreate {
    id: EntityId;

    // The blueprint (TBLU) of the template this entity belongs to. When set, the entity is reported as
    // `{ id, source: "game", tblu }` and can be selected that way, as well as with `{ id, source: "editor" }`.
    tblu?: ResourceId;

    // The logical parent. It can be another entity in the same request.
    parent: EntitySelector;

    name: string;
    factory: ResourceId;
    blueprint: ResourceId;

    properties: Record<PropertyName, SubEntityPropertyValue>;

    // Pins are not applied yet.

    // Only connections from entities outside the request are listed, connections between the same request appear in the source's `outboundPins`.
    inboundPins?: PinConnectionToCreate[];
    outboundPins?: PinConnectionToCreate[];
}

interface PinConnectionToCreate {
    from: EntitySelector;
    fromPin: PropertyName | number;

    to: EntitySelector;
    toPin: PropertyName | number;

    value?: PropertyValue | SubEntityReferenceValue;
}

type GameEntityDetails = GameEntity & EntityData;
type EditorEntityDetails = EditorEntity & EntityData;
type EntityDetails = GameEntityDetails | EditorEntityDetails;


// The actions the editor asks third party programs to do.
type EntityAction = 'forceSave' | 'clone' | 'reroom' | 'delete';

// Requests from a third party program to the editor.
declare namespace EditorRequests {
    // A hello message, which must be sent when the connection to the editor is
    // first established.
    interface Hello {
        type: 'hello';

        // The name of the third party program.
        identifier: string;
    }

    // Sets the bricks this program can save, replacing the ones it sent before.
    // The editor shows its entity actions while any program has a brick open, and sends them to all programs
    // that have sent this. It responds with `SavingChanged`.
    interface SetOpenBricks {
        type: 'setOpenBricks';

        // The TBLU hashes of the bricks.
        bricks: string[];

        // `true` if this program answers `AssetDropped`, so new entities are saved.
        savesSpawnedAssets?: boolean;
    }

    // Spawn an asset at a position and select it, as an answer to `AssetDropped`. Loading it can take a while.
    // The editor then sends `EntitySpawned`, or nothing if it couldn't be spawned.
    interface SpawnAsset {
        type: 'spawnAsset';

        // These are the same as in `AssetDropped`.
        resource: ResourceId;
        asset: string;
        position: Vec3;

        name: string;

        // The ID and the TBLU hash of the brick this entity is going to be saved with. Without them it's an
        // unsaved entity, which the user can force save later.
        entityId?: EntityId;
        tblu?: ResourceId;
    }

    // Add a change this program made to the editor's undo history, for example after handling an action.
    // When the user undoes or redoes it, the editor sends `UndoRequested` or `RedoRequested` with the same id.
    // The entry only works while this program is connected and has sent `SetOpenBricks`.
    interface AddUndoEntry {
        type: 'addUndoEntry';

        id: string;
    }

    // Show a message in the connected tools window.
    interface ShowMessage {
        type: 'showMessage';

        message: string;
        isError?: boolean;
    }

    // Ask the user a yes or no question. The editor responds with `ConfirmationAnswered`.
    interface AskConfirmation {
        type: 'askConfirmation';

        message: string;

        // A message id to include in the response in order to match it to the request.
        msgId: number;
    }

    interface SelectEntity {
        type: 'selectEntity';

        // The entity to select.
        entity: EntitySelector;
    }

    interface SetEntityTransform {
        type: 'setEntityTransform';

        // The entity to set the transform of.
        entity: EntitySelector

        // The new transform of the entity.
        transform: Transform;

        // `true` to set the transform relative to the parent, `false` to set it in world space.
        relative: boolean;
    }

    interface SpawnEntity {
        type: 'spawnEntity';

        // The id of the entity template (TEMP hash).
        templateId: ResourceId;

        // The id to assign to the new entity.
        entityId: EntityId;

        // A human-readable name for the entity.
        name: string;
    }

    interface SpawnQnEntity {
        type: 'spawnQnEntity';

        // The QN JSON data of the entity to spawn.
        qnJson: string;

        // The id to assign to the new entity.
        entityId: EntityId;

        // A human-readable name for the entity.
        name: string;

        // The TBLU hash of the brick this entity belongs to, if it was also added to that brick.
        tblu?: string;
    }

    interface CreateSubEntities {
        type: 'createSubEntities';

        entities: SubEntityToCreate[];
    }

    interface CreateEntityResources {
        type: 'createEntityResources';

        // The QN JSON data of the entity to create resources for.
        qnJson: string;
    }

    interface DestroyEntity {
        type: 'destroyEntity';

        // The entity to destroy.
        entity: EntitySelector;
    }

    interface SetEntityName {
        type: 'setEntityName';

        // The entity to set the name of.
        entity: EntitySelector;

        // The new name of the entity.
        name: string;
    }

    interface SetEntityProperty {
        type: 'setEntityProperty';

        // The entity to set the property of.
        entity: EntitySelector;

        // The name or id of the property to set.
        property: PropertyName | number;

        // The new value to give to the property, as it would appear in RT JSON.
        // For entity properties, provide an [EntitySelector] object or [null].
        value: unknown;
    }

    interface SignalEntityPin {
        type: 'signalEntityPin';

        // The entity to signal the pin of.
        entity: EntitySelector;

        // The name or id of the pin to signal.
        pin: PropertyName | number;

        // `true` if an output pin should be signaled, `false` if an input pin should be signaled.
        output: boolean;
    }

    // Request a list of spawned entities.
    interface ListEntities {
        type: 'listEntities';

        // `true` to only list entities spawned by the editor, `false` or undefined to list all entities.
        editorOnly?: boolean;

        // A message id to include in the response in order to match it to the request.
        msgId?: number;
    }

    interface GetEntityDetails {
        type: 'getEntityDetails';

        // The entity to get the details of.
        entity: EntitySelector;

        // A message id to include in the response in order to match it to the request.
        msgId?: number;
    }

    interface GetHitmanEntity {
        type: 'getHitmanEntity';

        // A message id to include in the response in order to match it to the request.
        msgId?: number;
    }

    interface GetCameraEntity {
        type: 'getCameraEntity';

        // A message id to include in the response in order to match it to the request.
        msgId?: number;
    }

    interface RebuildEntityTree {
        type: 'rebuildEntityTree';
    }
}

type EditorRequest =
    EditorRequests.Hello
    | EditorRequests.SetOpenBricks
    | EditorRequests.AddUndoEntry
    | EditorRequests.ShowMessage
    | EditorRequests.AskConfirmation
    | EditorRequests.SelectEntity
    | EditorRequests.SetEntityTransform
    | EditorRequests.SpawnEntity
    | EditorRequests.SpawnQnEntity
    | EditorRequests.SpawnAsset
    | EditorRequests.CreateSubEntities
    | EditorRequests.CreateEntityResources
    | EditorRequests.DestroyEntity
    | EditorRequests.SetEntityName
    | EditorRequests.SetEntityProperty
    | EditorRequests.SignalEntityPin
    | EditorRequests.ListEntities
    | EditorRequests.GetEntityDetails
    | EditorRequests.GetHitmanEntity
    | EditorRequests.GetCameraEntity
    | EditorRequests.RebuildEntityTree;

// Events from the editor to a third party program.
declare namespace EditorEvents {
    // A welcome message, which is sent in response to a hello message.
    interface Welcome {
        type: 'welcome';
    }

    interface Error {
        type: 'error';

        // The error message.
        message: string;

        // The message id of the request that caused the error, if any.
        msgId?: number;
    }

    // The user wants to change an entity in its brick. The editor hasn't changed anything itself.
    interface ActionRequested {
        type: 'actionRequested';

        action: EntityAction;
        entity: EntityDetails;

        // The name the user typed, if any, for `forceSave` and `clone`.
        name?: string;

        // The entity that `forceSave` or `reroom` should file this one with, if the user picked one.
        // Without one, `reroom` should use the entity's `room`.
        reference?: EntityDetails;
    }

    // The user dropped an asset into the game while saving is on. The editor doesn't spawn it until a program
    // answers with `SpawnAsset`. It's only sent to one program that set `savesSpawnedAssets`.
    interface AssetDropped {
        type: 'assetDropped';

        resource: ResourceId;

        // The path of the asset, `[assembly:...].pc_entitytype`.
        asset: string;

        name: string;
        position: Vec3;

        // The room the position is in.
        room?: EntitySelector;
    }

    // The user paused or resumed saving. While it's paused, the editor doesn't send changed transforms,
    // properties and names to clients that sent SetOpenBricks, so values read before the pause can be outdated.
    interface SavingChanged {
        type: 'savingChanged';

        isPaused: boolean;
    }

    // The user undid a change that this program added with `AddUndoEntry`.
    interface UndoRequested {
        type: 'undoRequested';

        id: string;
    }

    // The user redid a change that they undid before.
    interface RedoRequested {
        type: 'redoRequested';

        id: string;
    }

    interface ConfirmationAnswered {
        type: 'confirmationAnswered';

        confirmed: boolean;

        // The message id of the request.
        msgId: number;
    }

    interface EntitySelected {
        type: 'entitySelected';

        // The entity that was selected.
        entity: EntityDetails;
    }

    interface EntityDeselected {
        type: 'entityDeselected';
    }

    interface EntityTransformUpdated {
        type: 'entityTransformUpdated';

        // The entity whose transform was updated.
        entity: EntityDetails;
    }

    interface EntityNameUpdated {
        type: 'entityNameUpdated';

        // The new name.
        name: string;

        // The entity whose name was updated.
        entity: EntityDetails;
    }

    interface EntitySpawned {
        type: 'entitySpawned';

        // The entity that was spawned.
        entity: EntityDetails;
    }

    interface EntityDestroying {
        type: 'entityDestroying';

        // The id of the entity that is being destroyed.
        entityId: EntityId;
    }

    interface EntityPropertyChanged {
        type: 'entityPropertyChanged';

        // The entity that was updated.
        entity: EntityDetails;

        // The name or id of the property that was updated.
        property: string | number;

        // The new value of the property.
        value: PropertyValue;
    }

    interface SceneLoading {
        type: 'sceneLoading';

        // The name of the scene that is being loaded.
        scene: string;

        // The name of additional bricks that are being loaded.
        bricks: string[];
    }

    // The scene is being cleared (e.g. for a reload or a switch to a different scene).
    interface SceneClearing {
        type: 'sceneClearing';

        // Whether the scene is being cleared for a level reload.
        // If `false`, it means the game will transition to a different scene.
        forReload: boolean;
    }

    interface EntityListResponse {
        type: 'entityList';

        // The list of requested entities.
        entities: EntityBaseDetails[];

        // The message id of the request, if any.
        msgId?: number;
    }

    interface EntityDetailsResponse {
        type: 'entityDetails';

        // The details of the requested entity.
        entity: EntityDetails;

        // The message id of the request, if any.
        msgId?: number;
    }

    interface HitmanEntityResponse {
        type: 'hitmanEntity';

        // The details of the Hitman entity.
        entity: EntityDetails;

        // The message id of the request, if any.
        msgId?: number;
    }

    interface CameraEntityResponse {
        type: 'cameraEntity';

        // The details of the active camera entity.
        entity: EntityDetails;

        // The message id of the request, if any.
        msgId?: number;
    }

    interface EntityTreeRebuilt {
        type: 'entityTreeRebuilt';
    }
}

type EditorEvent =
    EditorEvents.Welcome
    | EditorEvents.Error
    | EditorEvents.ActionRequested
    | EditorEvents.SavingChanged
    | EditorEvents.UndoRequested
    | EditorEvents.RedoRequested
    | EditorEvents.ConfirmationAnswered
    | EditorEvents.EntitySelected
    | EditorEvents.EntityDeselected
    | EditorEvents.EntityTransformUpdated
    | EditorEvents.EntityNameUpdated
    | EditorEvents.EntitySpawned
    | EditorEvents.EntityDestroying
    | EditorEvents.EntityPropertyChanged
    | EditorEvents.SceneLoading
    | EditorEvents.SceneClearing
    | EditorEvents.EntityListResponse
    | EditorEvents.EntityDetailsResponse
    | EditorEvents.HitmanEntityResponse
    | EditorEvents.CameraEntityResponse
    | EditorEvents.EntityTreeRebuilt;