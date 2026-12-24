local M = {}

function M:OnCustomerReady()
    print("[Lua] OnCustomerReady")
    -- 想用 Lua 直接指定外观的话：
    -- self:ApplyCostume("halloween_pumpkin")
end

return M