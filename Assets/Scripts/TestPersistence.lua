-- TestPersistence.lua
-- Script de prueba para M1 Persistence Layer
-- Ejecutar desde la consola de debug: require('TestPersistence')

local Test = {}

function Test.Run()
    print("=== TEST PERSISTENCE M1 ===")
    print("")

    -- 1. FileSystem.save / FileSystem.load
    print("[1] FileSystem.save / load")
    local data = {
        playerName = "Red",
        badges = 3,
        team = { "Pikachu", "Charizard", "Blastoise" },
        position = { x = 10.5, y = 0, z = -3.2 },
        alive = true
    }
    local ok = FileSystem.save("test_data.json", data)
    print("  save: " .. tostring(ok))

    local loaded = FileSystem.load("test_data.json")
    if loaded then
        print("  load OK:")
        print("    playerName = " .. tostring(loaded.playerName))
        print("    badges = " .. tostring(loaded.badges))
        print("    team[1] = " .. tostring(loaded.team[1]))
        print("    position.x = " .. tostring(loaded.position.x))
        print("    alive = " .. tostring(loaded.alive))
    else
        print("  load FAILED")
    end
    print("")

    -- 2. FileSystem.exists / FileSystem.delete
    print("[2] FileSystem.exists / delete")
    print("  exists: " .. tostring(FileSystem.exists("test_data.json")))
    FileSystem.delete("test_data.json")
    print("  after delete: " .. tostring(FileSystem.exists("test_data.json")))
    print("")

    -- 3. Save slots
    print("[3] Save Slots")
    FileSystem.saveSlot(1, { name = "Red", playtime = 120, badges = 3 })
    FileSystem.saveSlot(2, { name = "Blue", playtime = 45, badges = 1 })
    print("  saved slots 1 and 2")

    print("  slot 1 exists: " .. tostring(FileSystem.slotExists(1)))
    print("  slot 3 exists: " .. tostring(FileSystem.slotExists(3)))

    local slots = FileSystem.listSlots()
    local slotStr = ""
    for i, s in ipairs(slots) do
        slotStr = slotStr .. tostring(s) .. " "
    end
    print("  available slots: " .. slotStr)

    local s1 = FileSystem.loadSlot(1)
    if s1 then
        print("  slot 1: " .. s1.name .. ", badges=" .. tostring(s1.badges))
    end

    FileSystem.deleteSlot(1)
    FileSystem.deleteSlot(2)
    print("  slots cleaned up")
    print("")

    -- 4. Config
    print("[4] Config save / load")
    Config.save("masterVolume", 0.75)
    Config.save("fullscreen", false)
    Config.save("resolution", { width = 1920, height = 1080 })
    Config.save("language", "es")

    print("  masterVolume = " .. tostring(Config.load("masterVolume")))
    print("  fullscreen = " .. tostring(Config.load("fullscreen")))
    local res = Config.load("resolution")
    if res then
        print("  resolution = " .. tostring(res.width) .. "x" .. tostring(res.height))
    end
    print("  language = " .. tostring(Config.load("language")))
    print("  missing key = " .. tostring(Config.load("nonexistent", "default_value")))
    print("  has 'language': " .. tostring(Config.has("language")))

    Config.remove("language")
    print("  after remove, has 'language': " .. tostring(Config.has("language")))
    print("")

    print("=== ALL TESTS DONE ===")
end

-- Auto-run when required
Test.Run()

return Test
