/**
 * Keeps `message`, one parsed `state` message of web_server's /events, in `states` (a Map by entity id), over what
 * the entity's earlier messages said: only the connect message carries an entity's full detail. Returns
 * `{ id, type }` when it reports an event entity firing, else null. On connect /events sends every entity with its
 * full detail, an event with its last type and its `event_types`: that is no fresh event.
 */
export function applyState(states, message) {
  states.set(message.id, { ...states.get(message.id), ...message });
  if (message.event_type === undefined || message.event_types !== undefined) {
    return null;
  }
  return { id: message.id, type: message.event_type };
}
