-- The launcher supplies a disposable config and a new empty project.
local root = os.getenv("NT1_TEST_ROOT")
if not root or reaper.CountTracks(0) ~= 0 then return end
local log = assert(io.open(root .. "/validation/reaper.txt","w"))
local function write(line) log:write(line .. "\n") log:flush() end
write(reaper.GetAppVersion())
reaper.GetSetProjectInfo(0,"PROJECT_SRATE",48000,true)
reaper.GetSetProjectInfo(0,"PROJECT_SRATE_USE",1,true)
reaper.InsertMedia(root .. "/validation/audio/dry.wav",0)
local track = reaper.GetTrack(0,0)
local fx = reaper.TrackFX_AddByName(track, "VST3: Borato NT-1 (Borato Company)", false, -1)
write("index " .. fx)
local bias
if fx >= 0 then
    local _, name = reaper.TrackFX_GetFXName(track,fx,"")
    write(name)
    local _, path = reaper.TrackFX_GetNamedConfigParm(track,fx,"fx_ident")
    if path:sub(1,#root):lower() == root:lower() then
        write("binary " .. path:sub(#root+2):gsub("\\","/"))
    else
        write("binary outside build")
    end
    local _, pdc = reaper.TrackFX_GetNamedConfigParm(track,fx,"pdc")
    write("PDC " .. pdc)
    for i=0,reaper.TrackFX_GetNumParams(track,fx)-1 do
        local _, label = reaper.TrackFX_GetParamName(track,fx,i,"")
        write(i .. " " .. label)
        if label == "BIAS" then bias = i end
        if label == "MIX" then reaper.TrackFX_SetParamNormalized(track,fx,i,1) end
    end
    reaper.GetSetProjectInfo_String(0,"RENDER_FILE",root .. "/build/host",true)
    reaper.GetSetProjectInfo_String(0,"RENDER_PATTERN","nt1",true)
    reaper.GetSetProjectInfo(0,"RENDER_BOUNDSFLAG",1,true)
    reaper.GetSetProjectInfo(0,"RENDER_SRATE",48000,true)
    reaper.GetSetProjectInfo(0,"RENDER_TAILFLAG",0,true)
end
reaper.Main_SaveProjectEx(0,root .. "/build/host/test.RPP",8)
if bias then
    local env = reaper.GetFXEnvelope(track,fx,bias,true)
    if env then
        local duration = reaper.GetProjectLength(0)
        reaper.DeleteEnvelopePointRange(env,-1,duration+1)
        for i,v in ipairs({.5,0,1}) do
            reaper.InsertEnvelopePoint(env,(i-1)*duration/3,v,1,0,false,true)
        end
        reaper.Envelope_SortPoints(env)
        write("bias points " .. reaper.CountEnvelopePoints(env))
        reaper.GetSetProjectInfo_String(0,"RENDER_PATTERN","automated",true)
        reaper.Main_SaveProjectEx(0,root .. "/build/host/automated.RPP",8)
    end
end
log:close()
reaper.Main_OnCommand(40004,0)
