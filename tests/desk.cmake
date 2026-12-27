# What a desktop brings to an app: file dialogs, dropped files, several windows, the close button, pictures (src/test/desk.c). CMakeLists.txt
# includes this.
#
#     desk_test(NAME EXIT "words for apps/desk.c" [[commands]] [cli.cmake's variables as KEY=value, with ~ between the items of a list])
function(desk_test name exit words do)
    set(set)
    foreach(pair IN LISTS ARGN)
        string(REPLACE "~" "\\;" pair "${pair}")
        list(APPEND set "${pair}")
    endforeach()
    string(REPLACE ";" "\\;" do "${do}")
    if(NOT "${ARGN}" MATCHES "SAW=")   # the last word is the app's log file
        string(APPEND words " log.txt")
    endif()
    string(STRIP "${words}" words)
    string(REPLACE " " "\\;" words "${words}")
    if(NOT "${set}" MATCHES "(^|;)ARGS=")
        list(APPEND set "ARGS=--\\;${words}")
    endif()
    cli_test(desk_${name} ${exit} "APP=$<TARGET_FILE:app_desk>;DO=${do};${set}")
endfunction()

# File dialogs. The app gets a full path with the system's own slashes, wherever it is by then.
set(files "FILES=in/a.txt~in/b.MD~in/c.png~in/d.tar.gz~in/tar.gz")
desk_test(open 0 "read" [[answer-dialog "in/a.txt"; click button "Open"]] ${files} "SAW=open a.txt with something in it~closed")
desk_test(open_as_windows_writes_it 0 "" [[answer-dialog "./in/../in//b.MD"; click button "Open"]] ${files} "SAW=open b.MD~closed")
if(WIN32)
    desk_test(open_with_backslashes 0 "read" [[answer-dialog "in\\b.MD"; click button "Open"]] ${files} "SAW=open b.MD with something in it~closed")
endif()
desk_test(open_letters 0 "" [[answer-dialog "ä ö/ü.txt"; click button "Open"]] "FILES=ä ö/ü.txt" "SAW=open ü.txt~closed")
desk_test(open_from_elsewhere 0 "read elsewhere" [[answer-dialog "in/a.txt"; click button "Open"]] ${files} "SAW=open a.txt with something in it~closed")
desk_test(open_two_dots 0 "" [[answer-dialog "in/d.tar.gz"; click button "Open"]] ${files} "SAW=open d.tar.gz~closed")
desk_test(save 0 "" [[answer-dialog "in/new.txt"; click button "Save"]] ${files} "SAW=save new.txt~closed")
desk_test(save_without_an_ending 0 "" [[answer-dialog "in/new"; click button "Save"]] ${files} "SAW=save new~closed")
desk_test(save_over_a_file 0 "" [[answer-dialog "in/a.txt"; click button "Save"]] ${files} "SAW=save a.txt~closed")
desk_test(folder 0 "" [[answer-dialog "in"; click button "Folder"]] ${files} "SAW=folder in~closed")
desk_test(cancel 0 "" [[answer-dialog cancel; click button "Open"; answer-dialog cancel; click button "Save"]] "SAW=open cancelled~save cancelled~closed")
desk_test(answers_queue_up 0 "" [[answer-dialog "in/a.txt"; answer-dialog cancel; click button "Open"; click button "Open"]] ${files} "SAW=open a.txt~open cancelled~closed")
desk_test(two_dialogs_at_once 0 "" [[answer-dialog "in/a.txt"; answer-dialog "in/x"; click button "Both"]] ${files} "SAW=open a.txt~save x~closed")
desk_test(dialog_at_the_start 0 "dialog-first" [[answer-dialog "in/a.txt"; expect text "Clicks 0"]] ${files} "SAW=open a.txt~closed")
desk_test(dialog_late 0 "" [[answer-dialog "in/a.txt"; click button "Late"]] ${files} "SAW=open a.txt~closed")
desk_test(dialog_takes_the_keyboard 0 "two focus" [[window "Second"; click button "Tell"; answer-dialog cancel; window "Desk"; click button "Open"]]
    "SAW=second has the keyboard~told in the second window~second lost the keyboard~open cancelled~closed")

desk_test(unanswered 1 "" [[click button "Count"; click button "Open"]]
    "MATCH=FAIL -c  click button \"Open\"\n  the app opened a file dialog: put answer-dialog \"path\" before this line\n  dialog   it opens a file that ends in .txt, .md, .tar.gz\n  after    click button \"Count\"\n  picture  bare-test/cmd-2.png"
    PICTURE=bare-test/cmd-2.png "SAW=closed")
desk_test(unanswered_late 1 "" [[click button "Late"; expect text "Clicks 0"]] "MATCH=FAIL -c  click button \"Late\"\n  the app opened a file dialog: put answer-dialog \"path\" before this line")
desk_test(unanswered_second 1 "" [[answer-dialog cancel; click button "Both"]] "MATCH=FAIL -c  click button \"Both\"\n  the app opened a file dialog: put")
desk_test(unanswered_at_the_start 1 "dialog-first" [[click button "Count"]] "MATCH=FAIL the app\n  the app opened a file dialog when it started: put answer-dialog \"path\" in the first line")
desk_test(unanswered_no_commands 1 "dialog-first" [[]] "MATCH=FAIL the app\n  the app opened a file dialog when it started")
desk_test(unanswered_tree 1 "dialog-first" [[]] WORD=tree "MATCH=FAIL the app\n  the app opened a file dialog when it started")
desk_test(answer_missing 1 "" [[answer-dialog "in/nope.txt"; click button "Open"]] ${files}
    "MATCH=FAIL -c  click button \"Open\"\n  there is no file in/nope.txt to answer the dialog with\n  looked   [^\n]*nope.txt\n  answer   answer-dialog \"in/nope.txt\"" "SAW=closed")
desk_test(answer_is_a_folder 1 "" [[answer-dialog "in"; click button "Open any"]] ${files} "MATCH=in is a folder, and this dialog picks a file")
desk_test(answer_is_a_file 1 "" [[answer-dialog "in/a.txt"; click button "Folder"]] ${files} "MATCH=in/a.txt is a file, and this dialog picks a folder")
desk_test(answer_no_folder 1 "" [[answer-dialog "no"; click button "Folder"]] "MATCH=there is no folder no to answer")
desk_test(answer_save_no_folder 1 "" [[answer-dialog "no/new.txt"; click button "Save"]] "MATCH=there is no folder to save no/new.txt in")
desk_test(answer_save_folder 1 "" [[answer-dialog "in"; click button "Save"]] ${files} "MATCH=in is a folder, and this dialog saves a file")
desk_test(answer_save_slash 1 "" [[answer-dialog "in/new/"; click button "Save"]] ${files} "MATCH=in/new/ is no name for a file")
if(WIN32)   # names of devices, with any ending
    foreach(name nul CON.txt Com1.tar.gz)
        desk_test(save_as_${name} 1 "" "answer-dialog \"${name}\"; click button \"Save\"" "MATCH=  ${name} is no name for a file\n")
    endforeach()
    desk_test(save_as_console 0 "" [[answer-dialog "console.txt"; click button "Save"]] "SAW=save console.txt~closed")
endif()
desk_test(answer_filtered 1 "" [[answer-dialog "in/c.png"; click button "Open"]] ${files} "MATCH=the dialog doesn't show in/c.png: it is for files that end in .txt, .md, .tar.gz" "SAW=closed")
desk_test(answer_filtered_whole_ending 1 "" [[answer-dialog "in/tar.gz"; click button "Open"]] ${files} "MATCH=the dialog doesn't show in/tar.gz")
desk_test(answer_not_filtered 0 "" [[answer-dialog "in/c.png"; click button "Open any"]] ${files} "SAW=open c.png~closed")
desk_test(filter_is_wrong 1 "" [[answer-dialog "in/a.txt"; click button "Open wrongly"]] ${files} "MATCH=mistake in the app: no system opens this file dialog.*\\*.txt")
desk_test(answer_unused 1 "" [[answer-dialog "in/a.txt"; answer-dialog cancel; click button "Open"; expect text "Clicks 0"]] ${files}
    "MATCH=^failed .*FAIL -c  answer-dialog cancel\n  no file dialog came for this answer: the app never asked\n  picture  bare-test/cmd-2.png")
desk_test(answer_unused_at_an_exit 1 "" [[answer-dialog cancel; click button "Quit"; expect exit]] "MATCH=FAIL -c  answer-dialog cancel\n  no file dialog came for this answer" NOT_MATCH=passed)
desk_test(dialog_then_quit 1 "" [[answer-dialog cancel; click button "Ask and quit"; expect exit]] "MATCH=the app ended while its file dialog was open" NOT_MATCH=passed)
desk_test(dialog_then_quit_unanswered 1 "" [[click button "Ask and quit"; expect exit]] "MATCH=the app opened a file dialog: put answer-dialog" NOT_MATCH=passed)

# Dropped files: where the mouse is.
desk_test(drop 0 "read" [[drop "in/a.txt"]] ${files} "SAW=files over~files gone~the window got a.txt with something in it~closed" "NOT_MATCH=note")
desk_test(drop_on_an_area 0 "" [[hover #right; drop "in/a.txt"; hover #left; drop "in"]] ${files}
    "SAW=files over~files gone~right got a.txt~files over~files gone~left got in~closed")
desk_test(drop_missing 1 "" [[drop "in/nope"]] "MATCH=there is no file in/nope to drop\n  looked   [^\n]*nope\n  picture" SAW=closed)
desk_test(drop_on_deaf_ears 0 "deaf" [[drop "in/a.txt"]] ${files} "MATCH=note the app didn't ask for the dropped file .bare_file_dropped.: drop")

desk_test(drop_beside_the_mouse 0 "two place" [[hover #left; window "Second"; hover button "Tell"; window "Desk"; drop "in/a.txt"]] ${files}
    "SAW=files over~files gone~the window got a.txt~at 380,210~closed"
    "MATCH=note the mouse was in another window, so the file was dropped in the middle of this one, at 380,210: drop")
desk_test(drop_after_a_hover 0 "place" [[hover #right; drop "in/a.txt"]] ${files} "SAW=files over~files gone~right got a.txt~at 166,134~closed" NOT_MATCH=note)
desk_test(drop_after_the_window_shrank 0 "place" [[hover #right; resize 150x100; drop "in/a.txt"]] ${files} "SAW=size 150x100~files over~files gone~the window got a.txt~at 75,50~closed"
    "MATCH=note the mouse was outside the window, so the file was dropped in the middle of it, at 75,50: drop")
desk_test(drop_a_file_as_a_folder 1 "" [[drop "in/a.txt/."]] ${files} "MATCH=there is no file in/a.txt/. to drop")
desk_test(open_a_file_as_a_folder 1 "" [[answer-dialog "in/a.txt/."; click button "Open"]] ${files} "MATCH=there is no file in/a.txt/. to answer the dialog with")
if(WIN32)   # which finds a.txt for all of these, but no dialog gives such a name to an app
    set(word 0)
    foreach(name "in/a.txt." "in/a.txt " "in./a.txt")
        math(EXPR word "${word} + 1")
        desk_test(open_a_lost_end_${word} 1 "" "answer-dialog \"${name}\"; click button \"Open\"" ${files} "MATCH=${name} has a name in it that ends in a dot or a space: Windows doesn't keep that")
        desk_test(drop_a_lost_end_${word} 1 "" "drop \"${name}\"" ${files} "MATCH=${name} has a name in it that ends in a dot or a space")
    endforeach()
    desk_test(save_with_a_dot 1 "" [[answer-dialog "new.txt."; click button "Save"]] "MATCH=new.txt. has a name in it that ends in a dot")
endif()

# A window that goes while its file dialog is open: the user never got to answer.
foreach(first "" "answer-dialog cancel; ")
    string(LENGTH "${first}" n)
    desk_test(dialog_dies_with_its_window_${n} 1 "two" "${first}window \"Second\"; click button \"Ask and close\""
        "MATCH=FAIL -c  click button \"Ask and close\"\n  the window closed while its file dialog was open" "NOT_MATCH=never asked~passed")
endforeach()
desk_test(dialog_dies_then_a_window_opens 1 "two again" [[window "Second"; click button "Ask and close"]] "MATCH=the window closed while its file dialog was open" NOT_MATCH=passed)

# Windows.
desk_test(both_windows 0 "two" [[click button "Count"; expect text "Clicks 1"; window "Second"; click button "Tell"; expect text "Only here"; window "Desk"; expect text "Clicks 1"]]
    "SAW=told in the second window~closed" "NOT_MATCH=note")
desk_test(main_window_is_not_the_oldest 0 "before" [[expect text "Clicks 0"; window "Second"; expect text "Only here"]])
desk_test(a_click_moves_the_focus 0 "two focus" [[click button "Count"; window "Second"; click button "Tell"; window "Desk"; click button "Count"]]
    "SAW=second has the keyboard~second lost the keyboard~second has the keyboard~told in the second window~second lost the keyboard~closed")
desk_test(keys_go_to_the_window 0 "two" [[key esc; window "Second"; key esc; type "a" in edit "Two letters"; window "Desk"; type "b" in edit "Name"]]
    "SAW=esc in the desk~esc in the second window~name b~closed" "MATCH=note window \"Second\" had the keyboard, so \"Desk\" was activated first, as with Alt.Tab: key esc")
desk_test(no_keys_for_an_overlay 1 "two overlay" [[window "Second"; key esc]] "MATCH=this window never takes the keyboard: it is .no_focus")
desk_test(no_typing_in_an_overlay 1 "two overlay" [[window "Second"; type "a" in edit "Two letters"]] "MATCH=this window never takes the keyboard: it is .no_focus")
desk_test(no_close_for_an_overlay 1 "two overlay" [[window "Second"; close]] "MATCH=a user can't close this window: it has no close button")
desk_test(window_opened_by_a_click 0 "" [[click button "Second"; window "Second"; click button "Close me"; window "Desk"; click button "Count"]] "SAW=second window closed~closed")
desk_test(window_unknown 1 "two" [[window "Secnd"]] "MATCH=no open window has this title\n  open     \"Desk\"\n  open     \"Second\"\n")
desk_test(window_twice 1 "many" [[window "Same"]] "MATCH=2 open windows have this title\n  open     \"Desk\"\n  open     \"Same\"\n  open     \"Same\"\n")
desk_test(window_hidden 1 "two" [[window "Second"; click button "Hide me"; window "Desk"; window "Second"]] "MATCH=this window is hidden.*open     \"Second\"   ! hidden")
desk_test(window_hides_while_picked 1 "two" [[window "Second"; click button "Hide me"; click button "Tell"]] "MATCH=FAIL -c  click button \"Tell\"\n  the window \"Second\" is hidden now: pick another with window \"title\"\n  open     \"Desk\"")
foreach(do "click button \"Count\"" "expect text \"Clicks 0\"" "expect text \"Only here\" gone" "expect text \"Nope\" absent" "tree" "key a" "type \"a\"" "close" "drop \"in\"" "resize 300x300" "shot \"a.png\"")
    string(REGEX REPLACE "[^a-z]+" "_" what "${do}")
    desk_test(window_closed_then_${what} 1 "two" "window \"Second\"; click button \"Close me\"; ${do}" ${files}
        "MATCH=\n  the window \"Second\" closed: pick another with window \"title\"\n  open     \"Desk\"\n  after    click button \"Close me\"\n  picture  none: the window closed")
endforeach()
desk_test(window_closed_and_another 1 "two" [[window "Second"; click button "Close me"; window "Desk"; click button "Second"; window "Second"; click button "Tell"; click button "Close me"; expect text "Clicks 0"]]
    "MATCH=FAIL -c  expect text \"Clicks 0\"\n  the window \"Second\" closed")
desk_test(it_is_in_the_other_window 1 "two" [[click button "Tell"]] "MATCH=no element matches.*\n  window   \"Second\" has it: write window \"Second\" before this line\n")
desk_test(gone_is_for_one_window 1 "two" [[expect text "Clicks 0"; window "Second"; expect text "Clicks 0" gone]] "MATCH=it was in the window \"Desk\", which is still open")
desk_test(gone_with_its_window 0 "two" [[window "Second"; close; window "Desk"; expect text "Only here" gone]] "MATCH=^passed" NOT_MATCH=note)
desk_test(gone_but_its_window_is_open 1 "two" [[expect text "Only here" gone]] "MATCH=it was in the window \"Second\", which is still open" "NOT_MATCH=never there")
desk_test(gone_but_its_window_is_hidden 1 "two" [[window "Second"; click button "Hide me"; window "Desk"; expect text "Only here" gone]] "MATCH=it was in the window \"Second\", which is hidden, but not closed")
desk_test(gone_there_but_here 1 "two same-text" [[window "Second"; close; window "Desk"; expect text "Only here" gone]] "MATCH=it is still there")
desk_test(gone_but_its_window_came_back_hidden 1 "" [[click button "Second"; window "Second"; expect text "Only here"; close; window "Desk"; click button "Second"; window "Second"; click button "Hide me"; window "Desk"; expect text "Only here" gone]]
    "MATCH=it was in the window \"Second\", which is hidden, but not closed" NOT_MATCH=passed)
desk_test(gone_but_its_window_came_back 1 "" [[click button "Second"; window "Second"; expect text "Only here"; close; window "Desk"; click button "Second"; window "Second"; expect text "Only here"; window "Desk"; expect text "Only here" gone]]
    "MATCH=it was in the window \"Second\", which is still open" NOT_MATCH=passed)
desk_test(gone_in_another_window 0 "two" [[window "Second"; expect text "Only here"; window "Desk"; expect text "Only here" absent; expect text "Clicks 1" absent; click button "Count"; click button "Count"; expect text "Clicks 1" gone]])
desk_test(mistake_in_the_other_window 1 "two twins" [[click button "Count"]] "MATCH=mistake in the app: duplicate element id at [^\n]*desk.c")
desk_test(note_of_the_other_window 0 "two noisy" [[click button "Count"]] "MATCH=note bare: bare_image_free: image 12345")

# It closes in the middle of a command, and the app goes on.
desk_test(closes_on_hover 1 "two" [[window "Second"; click button "On hover"]] "MATCH=the window closed when the mouse was on it\n  open     \"Desk\"\n" "SAW=second window closed~closed")
desk_test(closes_on_hover_only 0 "two" [[window "Second"; hover button "On hover"; window "Desk"; click button "Count"]])
desk_test(closes_on_press 0 "two" [[window "Second"; click button "On press"; window "Desk"; click button "Count"; expect text "Clicks 1"]] "SAW=second window closed~closed")
desk_test(closes_on_press_twice 1 "two" [[window "Second"; double-click button "On press"]] "MATCH=the first click of the two made it go away")
desk_test(closes_while_typing 1 "two" [[window "Second"; type "abcd" in edit "Two letters"]] "MATCH=the window closed before \"cd\" was typed")
desk_test(closes_after_typing 0 "two" [[window "Second"; type "ab" in edit "Two letters"; window "Desk"]])
desk_test(closes_while_dragging 1 "two" [[window "Second"; drag #grip by 200 0]] "MATCH=the window closed during the drag")
desk_test(default_moves_on 0 "" [[click button "Second"; window "Second"; close; window "Desk"; expect text "Clicks 0"]])

# The close button and the end.
desk_test(close 0 "" [[close; expect exit]] SAW=closed "MATCH=^passed" "NOT_MATCH=note")
desk_test(close_guarded 0 "guard" [[close; expect text "Really quit?"; click button "No"; expect text "Really quit?" gone; close; click button "Yes"; expect exit]]
    "SAW=asked to close~asked to close~closed")
desk_test(close_guarded_is_no_exit 1 "guard" [[close; expect exit]]
    "MATCH=FAIL -c  expect exit\n  the app is still open\n  window   \"Desk\"\n    text \"Really quit.\".*after    close\n  picture  bare-test/cmd-2.png")
desk_test(close_the_second 0 "two" [[window "Second"; close; window "Desk"; click button "Count"]])
# What a user presses gives the window the keyboard first, and a pop-up of the app closes without it.
desk_test(close_past_a_popup 0 "two pop guard" [[window "Desk"; close; expect text "Really quit?"]] "SAW=second window closed~asked to close, the pop-up is closed~closed")
desk_test(resize_past_a_popup 0 "two pop" [[resize 600x400]] "SAW=second window closed~size 600x400, the pop-up is closed~closed")
desk_test(close_an_overlay_with_a_frame 0 "two no-keyboard" [[window "Second"; close; window "Desk"]])
desk_test(quit_by_another_thread 0 "" [[click button "Exit elsewhere"; expect exit]] "MATCH=^passed")
desk_test(quit_by_another_thread_too_early 1 "" [[click button "Exit elsewhere"; click button "Count"]] "MATCH=^failed .*before the script was done")
desk_test(quit_by_another_thread_meanwhile 1 "" [[click button "Exit in between"; expect text "Nope"; click button "Count"]] "MATCH=^failed .*before the script was done.*during -c  expect text \"Nope\"")
desk_test(quit_with_a_mistake 1 "late-mistake" [[click button "Quit"; expect exit]] "MATCH=^failed .*the app ended after the last command.*mistake in the app: " "NOT_MATCH=before the script was done")
desk_test(quit 0 "" [[click button "Quit"; expect exit]] "MATCH=^passed")
desk_test(quit_by_key 0 "" [[key q; expect exit]] "MATCH=^passed")
desk_test(quit_later 0 "" [[click button "Quit in a second"; expect exit]] "MATCH=^passed")
desk_test(quit_while_waiting 0 "" [[click button "Quit in a second"; wait 3; expect exit]] "MATCH=^passed")
desk_test(quit_by_exit 0 "" [[click button "Exit"; expect exit]] "MATCH=^passed")
desk_test(quit_without_bare_quit 0 "no-quit" [[click button "Quit"; expect exit]] "MATCH=^passed")
desk_test(quit_unexpected 1 "" [[click button "Quit"]] "MATCH=^failed .*the app ended.*\n  during -c  click button \"Quit\"\n  if that is right, end the script with expect exit" NOT_MATCH=passed)
desk_test(quit_too_early 1 "" [[click button "Quit"; click button "Count"; expect exit]] "MATCH=^failed .*before the script was done.*\n  during -c  click button \"Quit\"" "NOT_MATCH=passed~if that is right")
desk_test(quit_while_typing 1 "" [[key esc; click edit "Name"; type "abc"; expect exit]] "MATCH=still open")
desk_test(quit_with_a_code 1 "code" [[close; expect exit]] "MATCH=^failed .*the app ended with exit code 3, and expect exit needs 0" NOT_MATCH=passed)
desk_test(crash_while_closing 2 "late-crash" [[close; expect exit]] "MATCH=^crashed .*while closing" NOT_MATCH=passed)
desk_test(crash_while_closing_unexpected 2 "late-crash" [[close]] "MATCH=^crashed " NOT_MATCH=passed)
desk_test(exit_and_tree 2 "" [[close; expect exit]] WORD=tree "MATCH=leave out expect exit")

# Its size.
desk_test(resize 0 "" [[resize 600x400; expect text "Clicks 0"; resize 300x300]] "SAW=size 600x400~size 300x300~closed" "NOT_MATCH=note")
desk_test(resize_scaled 0 "" [[resize 600x400]] "ARGS=--scale~1.5" "MATCH=^passed" "NOT_MATCH=note")
desk_test(resize_zoomed 0 "zoom" [[resize 600x400; expect text "Clicks 0"; resize 100x100]] "SAW=size 600x400~size 150x100~closed" "MATCH=note the window is 150x100 after it, as its smallest size is 150x80")
desk_test(resize_too_large_zoomed 1 "zoom" [[resize 3000x400]] "MATCH=no window can be larger than 2560x1440 with the app's zoom")
desk_test(resize_too_small 0 "" [[resize 100x100]] "SAW=size 150x100~closed" "MATCH=note the window is 150x100 after it, as its smallest size is 150x80: resize 100x100")
desk_test(resize_too_large 1 "" [[resize 4000x400]] "MATCH=no window can be larger than 3840x2160" SAW=closed)
desk_test(resize_too_large_scaled 1 "" [[resize 3000x400]] "ARGS=--scale~1.5" "MATCH=no window can be larger than 2560x1440 at this --scale")
desk_test(resize_fixed 1 "fixed" [[resize 600x400]] "MATCH=a user can't resize this window: it is .fixed" SAW=closed)
desk_test(resize_undone 1 "anchored" [[resize 600x400]] "MATCH=it went back to 200x100")

# Pictures.
desk_test(shot 0 "small" [[shot "a.png"]] PICTURE=a.png PICTURE_IS=000000c800000064)
desk_test(shot_scaled 0 "small" [[shot "new/ä b/a.png"; shot "new/ä b/a.png"]] "ARGS=--scale~2~--~small~log.txt" "PICTURE=new/ä b/a.png" PICTURE_IS=00000190000000c8)
desk_test(shot_from_elsewhere 0 "small elsewhere" [[shot "x/a.png"]] PICTURE=x/a.png)
desk_test(shot_of_the_second 0 "two" [[window "Second"; shot "b.png"]] PICTURE=b.png PICTURE_IS=0000012c000001a4)
desk_test(shot_after_a_resize 0 "" [[resize 300x200; shot "b.png"]] PICTURE=b.png PICTURE_IS=0000012c000000c8)
desk_test(shot_impossible 1 "" [[shot "in/a.txt/b.png"]] ${files} "MATCH=can't write in/a.txt/b.png")
desk_test(shot_on_a_folder 1 "" [[shot "in/b.png"]] "FILES=in/b.png/" "MATCH=can't write in/b.png")

foreach(do "click button \"Tell\"" "drop \"in/a.txt\"")
    string(REGEX MATCH "^[a-z]+" name "${do}")
    desk_test(${name}_through_a_window 1 "two through" "window \"Second\"; ${do}" ${files} "MATCH=the mouse goes through this window: it is .click_through")
endforeach()

# The window is gone, and the process never ends: a user finds it in the task manager.
cli_test(desk_hang_while_closing 2 "APP=$<TARGET_FILE:app_hang>" "DO=close\; expect exit" "ARGS=--timeout\;2\;--\;after"
         "MATCH=timed out.*it had all of the commands, and didn't end after them" NOT_MATCH=passed)
