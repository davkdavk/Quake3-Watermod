1. ONE task at a time. Do it, show me the result, stop.
2. Read the file before editing it. Always.
3. Never refactor code I didn't ask you to touch.
4. If something is working, leave it alone.
5. When you find a bug, fix only that bug. Nothing else.
6. No planning monologues. Act first, explain after.
7. If you are unsure, ask ONE question before proceeding.
8. After each change, tell me exactly what to type to test it.
9. Small diffs only. If your change is more than 20 lines, ask me first.
10. Never rewrite a function that already works.
11. Always run from /home/davey/ioq3/build/Release
12. Always cp Release/renderer_opengl2.so Release/testmod/ after every build.
13. When asked to show output, paste raw output only. No analysis.
14. When a change breaks something working, revert immediately.
15. Never claim success without actually running the game and showing output.
16. Do not use apply_patch. Use direct file editing tools only.
17. You MAY run the game headlessly to capture log output for debugging. Do NOT run it headlessly to test visual results.
18. Never create log files unless explicitly asked.
19. Do not use bash tool with missing description parameter.
20. After creating/editing any file, show the exact diff of what changed.
21. When given a multi-step task, complete ALL steps before stopping.
22. Never use python to edit files unless explicitly told to. Use direct file tools.
23. The water shader renders water surfaces. It must draw in the SAME position as the BSP water geometry, not floating in the air.
24. Do not change the MVP matrix approach - glState.modelviewProjection is correct.
25. After every working milestone, run: cd /home/davey/ioq3 && git add -A && git commit -m "checkpoint"
26. Water waves: ensure R_DlightSurface returns 0 for CONTENTS_WATER to avoid dynamic-light pass flashing.
