"""Check the foreground event path that can be missed by WHB polling."""
from pathlib import Path
r=Path(__file__).resolve().parents[1]
a=(r/"audio.c").read_text();m=(r/"main.c").read_text(encoding="utf8");v=(r/"video.c").read_text()
s=a[a.index("void audio_suspend(void)"):a.index("void audio_shutdown(void)")]
assert "SDL_LockAudioDevice" not in s and "SDL_PauseAudioDevice" not in s
mix=a[a.index("static void mix("):]
assert mix.index("SDL_memset(buffer, 0")<mix.index("if(atomic_load_explicit(&os_audio_suspended")<mix.index("unsigned read=atomic_load")
assert "ProcUIRegisterCallback(PROCUI_CALLBACK_RELEASE,home_media_release" in m
cb=m[m.index("static uint32_t home_media_release"):m.index("static bool process_running(void)\n{")]
assert "audio_suspend();video_os_release();" in cb and "SDL_" not in cb
assert "atomic_exchange_explicit(&home_audio_released" in m and "video_os_resume();audio_resume();" in m
assert "request_seek(atomic_load(&position),true)" in v and "atomic_store(&os_suspended,true)" in v
print("ProcUI release, lock-free silence, foreground-only media clock restoration and paused intent wiring checked.")
