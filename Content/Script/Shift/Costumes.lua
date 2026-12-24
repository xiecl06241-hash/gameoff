local M = {}

-- 万圣节窗口：10/20 ~ 11/02
local function IsHalloween()
    local t = os.date("*t")
    return (t.month == 10 and t.day >= 20) or (t.month == 11 and t.day <= 2)
end

function M:ResolveCostumeId(NightIndex, CustomerIndex, bMonster)
    if not IsHalloween() then
        return "None"                       -- 回落给 JSON/C++ 兜底
    end
    if bMonster then
        return "halloween_ghoul"
    end
    local order = { "halloween_pumpkin", "halloween_witch" }
    return order[(CustomerIndex % #order) + 1]
end

return M