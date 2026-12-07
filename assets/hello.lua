-- This script runs in a static Lua 5.4 VM. It has no filesystem or network bindings.
local clicks = 0
return function()
    clicks = clicks + 1
    return "Hello from Lua!  #" .. clicks
end
