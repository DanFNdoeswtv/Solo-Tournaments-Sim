const Profile = require("../wrappers/profile");

// Jinxed: SetCosmeticLockerSlots, the locker of the newer builds (19.x and later, the in-game locker too) saves
// several slots at once. LawinServer only had SetCosmeticLockerSlot (one slot). The body is the locker
// ("targetItemId" or "lockerItem") and "loadoutData", whose slots are read in the shapes the builds use:
//   { slots: { Character: { items: [...], activeVariants: [...] }, ... } }       (same as locker_slots_data)
//   { slots: [ { slotName / category, items / itemToSlot / equippedItemId, ... } ] }
// Every call is also written to logs/locker.log (src/routes/mcp.js).
const kSingleItemSlots = ["Character", "Backpack", "Pickaxe", "Glider", "SkyDiveContrail", "MusicPack", "LoadingScreen"];

module.exports = async (req, profile) => {
    const profileHandler = new Profile(profile);
    const lockerId = req.body.targetItemId || req.body.lockerItem || profile.stats.attributes.loadouts?.[profile.stats.attributes.active_loadout_index || 0];
    const locker = lockerId ? profile.items[lockerId] : null;
    const loadoutData = req.body.loadoutData || req.body.loadout || {};

    if (!locker || !locker.attributes) {
        return { profileChanges: [] };
    }

    const slotsData = locker.attributes.locker_slots_data || (locker.attributes.locker_slots_data = { slots: {} });
    if (!slotsData.slots) slotsData.slots = {};
    let changed = false;

    const setSlot = (category, items, activeVariants) => {
        if (!category || !Array.isArray(items)) return;
        const slot = slotsData.slots[category] || (slotsData.slots[category] = { items: [] });
        const cleaned = items.map((item) => typeof item === "string" ? item : (item?.itemId || item?.templateId || ""));
        slot.items = kSingleItemSlots.includes(category) ? [cleaned[0] || ""] : cleaned;
        if (Array.isArray(activeVariants)) slot.activeVariants = activeVariants;
        changed = true;
    };

    const slots = loadoutData.slots ?? loadoutData.lockerSlots ?? loadoutData;
    if (Array.isArray(slots)) {
        for (const entry of slots) {
            if (!entry) continue;
            const category = entry.slotName || entry.category || entry.slotTemplate;
            const items = entry.items ?? (entry.itemToSlot !== undefined ? [entry.itemToSlot] : entry.equippedItemId !== undefined ? [entry.equippedItemId] : undefined);
            if (items !== undefined && entry.slotIndex !== undefined && slotsData.slots[category]?.items && !kSingleItemSlots.includes(category)) {
                // one entry of a list slot (emotes, wraps)
                const current = slotsData.slots[category].items.slice();
                current[entry.slotIndex] = items[0] || "";
                setSlot(category, current, entry.activeVariants ?? entry.variantUpdates);
            } else {
                setSlot(category, items, entry.activeVariants ?? entry.variantUpdates);
            }
        }
    } else if (slots && typeof slots === "object") {
        for (const [category, value] of Object.entries(slots)) {
            if (!value || typeof value !== "object") continue;
            setSlot(category, value.items, value.activeVariants);
        }
    }

    if (changed) {
        profileHandler.changeItemAttribute(lockerId, "locker_slots_data", slotsData);
        profileHandler.saveProfile(`./profiles/${req.query.profileId || "athena"}.json`);
    }

    return {
        profileChanges: profileHandler.profileChanges
    };
};
