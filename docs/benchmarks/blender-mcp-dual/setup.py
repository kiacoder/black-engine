import bpy, sys, os
from pathlib import Path
root=Path(os.environ["MCP_BENCH_ROOT"])
lane=os.environ["MCP_BENCH_LANE"]
port=int(os.environ["BLENDER_MCP_PORT"])
if lane=="lab":
    sys.path.insert(0,str(root/"lab"/"addon"))
    import blender_mcp_addon as addon
    from blender_mcp_addon import mcp_to_blender_server as server, execute_interactive
    addon.register()
    server.start("127.0.0.1",port)
    bpy.app.timers.register(execute_interactive.run,first_interval=0.1,persistent=True)
else:
    sys.path.insert(0,str(root/"community-add-on"))
    import addon
    addon.register()
    addon._blendermcp_unregister_auto_start()
    if hasattr(addon,"_blendermcp_unregister_settings_migration"):addon._blendermcp_unregister_settings_migration()
    if hasattr(addon,"_addon_update_check_on_startup") and bpy.app.timers.is_registered(addon._addon_update_check_on_startup):bpy.app.timers.unregister(addon._addon_update_check_on_startup)
    bpy.types.blendermcp_server=addon.BlenderMCPServer(host="127.0.0.1",port=port)
    bpy.types.blendermcp_server.start()
    bpy.context.scene.blendermcp_server_running=True
(root/lane/"ready.txt").write_text(str(os.getpid()))
print("BENCH READY",lane,port,flush=True)
