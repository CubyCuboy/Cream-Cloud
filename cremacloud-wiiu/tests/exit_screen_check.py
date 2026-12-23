"""Exit feedback must be displayed before potentially blocking worker joins and unmount."""
from pathlib import Path
root=Path(__file__).resolve().parents[1]
main=(root/'main.c').read_text('utf8')
ui=(root/'ui.c').read_text('utf8')
start=main.index('if(graphics && update_exit_requested)ui_exit_screen(false,update_restart_requested);')
finish=main.index('if(update_exit_requested)ui_exit_screen(true,update_restart_requested);',start)
assert start < main.index('pthread_join(discovery.thread',start) < finish
assert finish < main.index('audio_shutdown();',finish) < main.index('ui_shutdown();',finish)
assert finish < main.index('update_apply_on_exit();',finish) < main.index('SYSLaunchMenu();',finish)
exit_screen=ui[ui.index('void ui_exit_screen'):ui.index('static void draw_downloads',ui.index('void ui_exit_screen'))]
for needle in ('ProcUIInForeground()', 'CC_TX_EXIT_RETURNING','CC_TX_EXIT_SAVING','CC_TX_EXIT_FINALIZING','CC_TX_EXIT_WAIT',
               'SDL_RenderPresent(renderer)', 'SDL_RenderPresent(pad_renderer)', 'present(SCREEN_DRC,&neutral)', 'present(SCREEN_TV,&neutral)'):
    assert needle in exit_screen,needle
assert 'draw_controller_pointer(' not in exit_screen
assert 'ui_touch(' not in exit_screen
print('Exit screen: terminal feedback on TV and DRC precedes blocking cleanup and preserves safe update ordering.')
