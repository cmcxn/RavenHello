local clicks = 0
return function()
    clicks = clicks + 1
    return "Hello from Lua!  #" .. clicks
end
