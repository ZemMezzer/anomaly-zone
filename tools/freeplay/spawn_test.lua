-- Run from the repository root with Lua 5.1 or LuaJIT.
dofile("xrRazom/gamedata/scripts/zone_freeplay.script")
local function point(t,x)
    return {kind=t,pos={x=x,z=0},name=tostring(x)}
end
local function solve(list,deny)
    local _,name,kind=choose({x=0,z=0},list,{},function(p,r)
        if p.x==0 then return {x=r,z=0} end
        if p.x~=deny then return p end
    end)
    return name,kind
end
assert(solve({point(2,36),point(1,100),point(1,70)})=="70")
assert(solve({point(1,0),point(1,34),point(2,50),point(3,40)})=="50")
assert(solve({point(1,80),point(2,20),point(3,60)},80)=="60")
assert(solve({point(3,1)})=="navigation")
assert(solve({})=="navigation")
assert(not choose({x=0,z=0},{point(1,90)},{},function() end))
print("Freeplay spawn selection passed")
