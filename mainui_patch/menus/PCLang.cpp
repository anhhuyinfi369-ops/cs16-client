/*
PCLang.cpp -- [cs16-pcmenu] built-in strings for mainui in Vietnamese and
[cs16-zh] Simplified Chinese.

ui_vietnamese is the menu language (Options -> Video -> Language):
  0 = English, 1 = Tieng Viet, 2 = Simplified Chinese (简体中文)
The strings are put into mainui's dictionary after the normal language files,
so every L( "..." ) and every text drawn by the PC windows is translated.
Key = English text or localization token.

Chinese needs a font with the Chinese letters: gfx/fonts/chinese.ttf
(cs16client-extras). While the menu is in Chinese every menu font uses it, and
the letters of s_pcZhChars are added to the font textures (the menu fonts only
render the letters they are given, see CFontManager::UploadTextureForFont).
The Chinese tables and s_pcZhChars are generated (mainui_patch/tools/gen_zh.py):
when a Chinese string gets a letter that is not in s_pcZhChars, add it there
and to the font (the font is a subset of Noto Sans SC).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "extdll_menu.h"
#include "BaseMenu.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

struct pcLangPair_t { const char *key, *vi; };

static const pcLangPair_t s_pcLangVi[] =
{
	{ "* Uses Opus Codec.\nOpen, royalty-free, highly versatile audio codec.", "* Dùng codec Opus.\nMở, miễn phí bản quyền, rất linh hoạt." },
	{ "Activate", "Kích hoạt" },
	{ "Add server", "Thêm máy chủ" },
	{ "Add, remove, edit touch buttons", "Thêm, xóa, sửa nút cảm ứng" },
	{ "Additive", "Cộng sáng" },
	{ "Adv. Controls", "Điều khiển nâng cao" },
	{ "Adv. Options", "Tùy chọn nâng cao" },
	{ "Allow download", "Cho phép tải về" },
	{ "Allow download of files from servers", "Cho phép tải file từ máy chủ" },
	{ "Alpha:", "Độ trong:" },
	{ "Apply selected profile", "Dùng hồ sơ đã chọn" },
	{ "Auto scale HUD", "Tự co giãn HUD" },
	{ "Axis binding map", "Gán trục" },
	{ "Blue:", "Lam:" },
	{ "Borderless", "Không viền" },
	{ "Built-in device gyroscope options", "Tùy chọn con quay của máy" },
	{ "Built-in touch actions", "Thao tác cảm ứng có sẵn" },
	{ "Builtin on-screen keyboard", "Bàn phím ảo có sẵn" },
	{ "Cancel file selection", "Hủy chọn file" },
	{ "Cap your game frame rate", "Giới hạn số khung hình" },
	{ "Causes the screen to 'spring' back to looking straight ahead when you move forward", "Màn hình tự nhìn thẳng lại khi bạn đi tới" },
	{ "Change gamepad axis and button settings", "Đổi trục và nút tay cầm" },
	{ "Change keyboard and mouse settings", "Đổi cài đặt bàn phím và chuột" },
	{ "Change screen size, video mode and gamma", "Đổi cỡ màn hình, chế độ hình và gamma" },
	{ "Change sound volume and quality", "Đổi âm lượng và chất lượng âm thanh" },
	{ "Change touch settings and buttons", "Đổi cài đặt và nút cảm ứng" },
	{ "Changing level on server", "Máy chủ đang đổi bản đồ" },
	{ "Check for updates", "Kiểm tra cập nhật" },
	{ "Check the Internet for updates?", "Kiểm tra cập nhật trên Internet?" },
	{ "Choose logo color", "Chọn màu logo" },
	{ "Choose your player name, and select visual options for your character", "Chọn tên và hình dáng nhân vật" },
	{ "Colors", "Màu" },
	{ "Command", "Lệnh" },
	{ "Command rate (cl_cmdrate)", "Tần suất lệnh (cl_cmdrate)" },
	{ "Command:", "Lệnh:" },
	{ "Connection problem", "Lỗi kết nối" },
	{ "Controls", "Điều khiển" },
	{ "Crosshair", "Tâm ngắm" },
	{ "DSL or PPTP with limited packet size", "DSL hoặc PPTP giới hạn gói tin" },
	{ "Deadzones", "Vùng chết" },
	{ "Delete", "Xóa" },
	{ "Delete saved game", "Xóa bản lưu" },
	{ "Delete selected button", "Xóa nút đã chọn" },
	{ "Delete selected button?", "Xóa nút đã chọn?" },
	{ "Delete selected profile?", "Xóa hồ sơ đã chọn?" },
	{ "Delete this saved game?", "Xóa bản lưu này?" },
	{ "Detail textures", "Texture chi tiết" },
	{ "Direct", "Trực tiếp" },
	{ "Direction:", "Hướng:" },
	{ "Disable DSP effects", "Tắt hiệu ứng DSP" },
	{ "Disconnect from server", "Ngắt kết nối máy chủ" },
	{ "Done", "Xong" },
	{ "Downloading %s \nfrom %s", "Đang tải %s \ntừ %s" },
	{ "During play, you can quickly save your game by pressing %s.\nLoad this game again by pressing %s.", "Khi chơi, bấm %s để lưu nhanh.\nBấm %s để tải lại bản lưu này." },
	{ "Editor", "Trình sửa" },
	{ "Enable Built-in Gyroscope", "Bật con quay của máy" },
	{ "Enable Gamepad Gyroscope", "Bật con quay tay cầm" },
	{ "Enable acceleration", "Bật gia tốc" },
	{ "Enable builtin on-screen keyboard in case your platform doesn't have any", "Bật bàn phím ảo nếu máy không có sẵn" },
	{ "Enable developer console", "Bật console nhà phát triển" },
	{ "Enable or disable grid", "Bật / tắt lưới" },
	{ "Enable or disable touch controls", "Bật / tắt điều khiển cảm ứng" },
	{ "Enable the weapon aiming crosshair", "Hiện tâm ngắm của súng" },
	{ "Enable touch", "Bật cảm ứng" },
	{ "Enable using game controller in game", "Dùng tay cầm trong game" },
	{ "Enable vibration", "Bật rung" },
	{ "Enter server Internet address\n(e.g., 209.255.10.255:27015)", "Nhập địa chỉ máy chủ\n(vd: 209.255.10.255:27015)" },
	{ "Evdev input (root)", "Đầu vào evdev (root)" },
	{ "Exponent", "Số mũ" },
	{ "Exponent factor, more aggressive (touch_exp_mult)", "Hệ số mũ, mạnh hơn (touch_exp_mult)" },
	{ "FPS limit", "Giới hạn FPS" },
	{ "Favorite", "Yêu thích" },
	{ "Female", "Nữ" },
	{ "Press again to select", "Bấm lần nữa để chọn nhân vật này" },
	{ "Favorites", "Yêu thích" },
	{ "Forward", "Tiến" },
	{ "Forward movement sensitivity", "Độ nhạy đi tới" },
	{ "Fullscreen", "Toàn màn hình" },
	{ "Game options", "Tùy chọn game" },
	{ "Go back to the Main menu", "Về menu chính" },
	{ "Go back to the previous menu", "Về menu trước" },
	{ "Green:", "Lục:" },
	{ "Grid", "Lưới" },
	{ "Gyro pitch deadzone", "Vùng chết con quay (ngẩng)" },
	{ "Gyro roll deadzone", "Vùng chết con quay (nghiêng)" },
	{ "Gyro yaw deadzone", "Vùng chết con quay (xoay)" },
	{ "Gyroscope", "Con quay" },
	{ "Hide", "Ẩn" },
	{ "History", "Lịch sử" },
	{ "Horizontal", "Ngang" },
	{ "Horizontal gyro sensitivity", "Độ nhạy con quay ngang" },
	{ "Horizontal look sensitivity", "Độ nhạy nhìn ngang" },
	{ "Horizontal wheel", "Con lăn ngang" },
	{ "How many commands sent to server per second", "Số lệnh gửi lên máy chủ mỗi giây" },
	{ "How many updates sent from server per second", "Số cập nhật máy chủ gửi về mỗi giây" },
	{ "IP", "IP" },
	{ "If you do not have touchscreen, or joystick, you will not be able to play without mouse.\nAre you sure to disable mouse?", "Nếu không có màn cảm ứng hoặc tay cầm, bạn sẽ không chơi được khi không có chuột.\nVẫn tắt chuột?" },
	{ "Ignore mouse", "Bỏ qua chuột" },
	{ "Ignore mouse input", "Không nhận chuột" },
	{ "In combination with your mouse look modifier, causes left-right movements to strafe instead of turn", "Khi giữ phím nhìn chuột, rê trái phải sẽ đi ngang thay vì xoay" },
	{ "Increase look precision", "Tăng độ chính xác khi nhìn" },
	{ "Input devices", "Thiết bị nhập" },
	{ "Internet game", "Chơi Internet" },
	{ "Invalid address", "Địa chỉ không hợp lệ" },
	{ "Invalid maxplayers value entered.\nPlease enter a value from 2 to %d.", "Số người chơi không hợp lệ.\nHãy nhập từ 2 đến %d." },
	{ "Invalid protocol", "Giao thức không hợp lệ" },
	{ "Invert", "Đảo" },
	{ "Invert forward movement axis", "Đảo trục đi tới" },
	{ "Invert horizontal gyro axis", "Đảo trục ngang con quay" },
	{ "Invert pitch axis", "Đảo trục ngẩng" },
	{ "Invert roll gyro axis", "Đảo trục nghiêng con quay" },
	{ "Invert side movement axis", "Đảo trục đi ngang" },
	{ "Invert vertical gyro axis", "Đảo trục dọc con quay" },
	{ "Invert yaw axis", "Đảo trục xoay" },
	{ "Join a network game will exit any current game, OK to exit?", "Vào game mạng sẽ thoát game hiện tại, đồng ý?" },
	{ "Join game", "Vào game" },
	{ "Keep this resolution? %i seconds remaining", "Giữ độ phân giải này? Còn %i giây" },
	{ "Kills", "Hạ gục" },
	{ "LAN game", "Chơi LAN" },
	{ "Limit traffic (bytes per second)", "Giới hạn lưu lượng (byte/giây)" },
	{ "Lock", "Khóa" },
	{ "Lock button editing", "Khóa sửa nút" },
	{ "Logo Color", "Màu logo" },
	{ "Look (touchpad)", "Nhìn (touchpad)" },
	{ "Look X", "Nhìn X" },
	{ "Look Y", "Nhìn Y" },
	{ "Look precision", "Độ chính xác nhìn" },
	{ "Look spring", "Tự nhìn thẳng" },
	{ "Look strafe", "Nhìn để đi ngang" },
	{ "MP", "MP" },
	{ "Move (D-Pad)", "Di chuyển (D-Pad)" },
	{ "Move (centered joystick)", "Di chuyển (cần giữa)" },
	{ "Move (joystick)", "Di chuyển (cần)" },
	{ "Mute when inactive", "Tắt tiếng khi ẩn game" },
	{ "Name", "Tên" },
	{ "Need for some servers. Will disable mouse in menu too", "Cần cho vài máy chủ. Cũng tắt chuột trong menu" },
	{ "Network speed (rate)", "Tốc độ mạng (rate)" },
	{ "New Button:", "Nút mới:" },
	{ "New Profile:", "Hồ sơ mới:" },
	{ "No logo", "Không logo" },
	{ "No preview", "Không có hình xem trước" },
	{ "Nonlinear looking (touch_nonlinear_look)", "Nhìn phi tuyến (touch_nonlinear_look)" },
	{ "Normal internet connection", "Kết nối Internet bình thường" },
	{ "Not supported on your GPU", "GPU của bạn không hỗ trợ" },
	{ "On-screen controls for touchscreen", "Nút điều khiển trên màn hình cảm ứng" },
	{ "Open interactive editor", "Mở trình sửa trực quan" },
	{ "Overbrights", "Tăng sáng" },
	{ "Pick", "Chọn" },
	{ "Pick command", "Chọn lệnh" },
	{ "Pick command from key bindings list", "Chọn lệnh từ danh sách phím" },
	{ "Ping", "Ping" },
	{ "Pitch", "Ngẩng" },
	{ "Play the demo chapter on selected difficulty", "Chơi màn demo với độ khó đã chọn" },
	{ "Player Name", "Tên người chơi" },
	{ "Players", "Người chơi" },
	{ "Please, choose another player name", "Hãy chọn tên khác" },
	{ "Power acceleration factor (touch_pow_factor)", "Hệ số gia tốc lũy thừa (touch_pow_factor)" },
	{ "Power factor", "Hệ số lũy thừa" },
	{ "Power multiplier", "Nhân lũy thừa" },
	{ "Pre-multiplier for pow (touch_pow_mult)", "Hệ số nhân trước (touch_pow_mult)" },
	{ "Preset:", "Mẫu:" },
	{ "Presets:", "Mẫu:" },
	{ "Press a key or button", "Bấm một phím hoặc nút" },
	{ "Press this to enable full mouse and keyboard control on Android", "Bấm để dùng đầy đủ chuột và bàn phím trên Android" },
	{ "Previews", "Xem trước" },
	{ "Profiles:", "Hồ sơ:" },
	{ "Really disconnect?", "Thật sự ngắt kết nối?" },
	{ "Red:", "Đỏ:" },
	{ "Refresh", "Làm mới" },
	{ "Reset", "Đặt lại" },
	{ "Reset all buttons?", "Đặt lại tất cả nút?" },
	{ "Reset sensitivity options?", "Đặt lại độ nhạy?" },
	{ "Reset touch to default state", "Đưa cảm ứng về mặc định" },
	{ "Restart the game to apply changes", "Khởi động lại game để áp dụng" },
	{ "Roll", "Nghiêng" },
	{ "SP", "SP" },
	{ "Save as new button", "Lưu thành nút mới" },
	{ "Save changed and go back to the Customize Menu", "Lưu và quay lại menu Tùy chỉnh" },
	{ "Save new profile", "Lưu hồ sơ mới" },
	{ "Save\\Load Game", "Lưu / Tải game" },
	{ "Screen size", "Cỡ màn hình" },
	{ "Select", "Chọn" },
	{ "Select network mode:", "Chọn chế độ mạng:" },
	{ "Select texture from list", "Chọn texture từ danh sách" },
	{ "Sensitivity", "Độ nhạy" },
	{ "Server 'ping' time:", "Ping máy chủ:" },
	{ "Server IP address:", "Địa chỉ IP máy chủ:" },
	{ "Server Options", "Tùy chọn máy chủ" },
	{ "Server Rule", "Luật máy chủ" },
	{ "Server already in favorites", "Máy chủ đã có trong Yêu thích" },
	{ "Server hostname:", "Tên máy chủ:" },
	{ "Set axis binding", "Gán trục" },
	{ "Set button additive draw mode", "Vẽ nút kiểu cộng sáng" },
	{ "Set grid size", "Cỡ lưới" },
	{ "Set up the game on the local area network", "Tạo game trong mạng LAN" },
	{ "Set video modes and configure 3D accelerators.", "Chọn chế độ hình và tăng tốc 3D." },
	{ "Set video options such as screen size, gamma and image quality.", "Chỉnh cỡ màn hình, gamma và chất lượng hình." },
	{ "Show 3D preview", "Xem trước 3D" },
	{ "Show button only in multiplayer", "Chỉ hiện nút khi chơi mạng" },
	{ "Show button only in singleplayer", "Chỉ hiện nút khi chơi đơn" },
	{ "Show console", "Hiện console" },
	{ "Show/hide button", "Hiện / ẩn nút" },
	{ "Side", "Ngang" },
	{ "Side movement sensitivity", "Độ nhạy đi ngang" },
	{ "Sideways tilt gyro sensitivity", "Độ nhạy nghiêng con quay" },
	{ "Size", "Cỡ" },
	{ "Skip", "Bỏ qua" },
	{ "Slow connection mode (64kbps)", "Mạng chậm (64kbps)" },
	{ "Spectate game", "Xem game" },
	{ "Spectate internet games", "Xem game Internet" },
	{ "Starting a new game will exit any current game, OK to exit?", "Bắt đầu game mới sẽ thoát game hiện tại, đồng ý?" },
	{ "Stripes:", "Sọc:" },
	{ "Texture alpha channel", "Kênh trong suốt" },
	{ "Texture blue channel", "Kênh lam" },
	{ "Texture filtering", "Lọc texture" },
	{ "Texture green channel", "Kênh lục" },
	{ "Texture red channel", "Kênh đỏ" },
	{ "Texture:", "Texture:" },
	{ "Time", "Thời gian" },
	{ "Title", "Tiêu đề" },
	{ "Toggle mouse, touch controls", "Bật / tắt chuột, cảm ứng" },
	{ "Too many lost packets while connecting!\nPlease select network settings", "Mất quá nhiều gói tin khi kết nối!\nHãy chọn cài đặt mạng" },
	{ "Touch", "Cảm ứng" },
	{ "Touch buttons", "Nút cảm ứng" },
	{ "Touch options", "Tùy chọn cảm ứng" },
	{ "Touch sensitivity and profile options", "Độ nhạy và hồ sơ cảm ứng" },
	{ "Turns on console when engine was run without -console or -dev parameter", "Bật console khi game chạy không có -console hoặc -dev" },
	{ "Unfavorite", "Bỏ yêu thích" },
	{ "Update", "Cập nhật" },
	{ "Update rate (cl_updaterate)", "Tần suất cập nhật (cl_updaterate)" },
	{ "Use Alpha DSP effects", "Dùng hiệu ứng DSP Alpha" },
	{ "Use NAT Bypass instead of direct mode", "Dùng NAT Bypass thay vì trực tiếp" },
	{ "Use VBO", "Dùng VBO" },
	{ "Use device motion sensors for aiming", "Ngắm bằng cảm biến chuyển động của máy" },
	{ "Use gamepad motion sensors for aiming", "Ngắm bằng cảm biến của tay cầm" },
	{ "Use selected file", "Dùng file đã chọn" },
	{ "Value", "Giá trị" },
	{ "Ver", "Bản" },
	{ "Vertical", "Dọc" },
	{ "Vertical gyro sensitivity", "Độ nhạy con quay dọc" },
	{ "Vertical look sensitivity", "Độ nhạy nhìn dọc" },
	{ "Vertical wheel", "Con lăn dọc" },
	{ "Vibration", "Rung" },
	{ "Video modes", "Chế độ hình" },
	{ "Video options", "Tùy chọn hình ảnh" },
	{ "View game info", "Xem thông tin game" },
	{ "View list of a game internet servers and join the one of your choice", "Xem danh sách máy chủ Internet và vào máy chủ bạn chọn" },
	{ "Visit web site", "Vào trang web" },
	{ "WON background is not available", "Không có nền WON" },
	{ "Water ripples", "Gợn nước" },
	{ "Window mode", "Chế độ cửa sổ" },
	{ "Windowed", "Cửa sổ" },
	{ "Yaw", "Xoay" },
	{ "^1WARNING: This is an experimental option and turning it on might break mods!^7\n\nReload the game or reconnect to the server to apply the settings.", "^1CẢNH BÁO: Đây là tùy chọn thử nghiệm, bật lên có thể làm hỏng mod!^7\n\nTải lại game hoặc kết nối lại máy chủ để áp dụng." },
	{ "any", "bất kỳ" },
	{ "any map", "mọi bản đồ" },
	{ "empty", "trống" },
	{ "full", "đầy" },
	{ "not empty", "không trống" },
	{ "not full", "chưa đầy" },
	{ "ping", "ping" },
	{ "GameUI_Action", "Hành động" },
	{ "GameUI_Alternate", "Phím phụ" },
	{ "GameUI_Apply", "Áp dụng" },
	{ "GameUI_Audio", "Âm thanh" },
	{ "GameUI_Auto", "Tự động" },
	{ "GameUI_AutoAim", "Tự ngắm" },
	{ "GameUI_AutoaimLabel", "Tự động ngắm" },
	{ "GameUI_Brightness", "Độ sáng" },
	{ "GameUI_Cancel", "Hủy" },
	{ "GameUI_ChangeGame", "Đổi game" },
	{ "GameUI_Console", "Console" },
	{ "GameUI_Disconnected", "Đã ngắt kết nối" },
	{ "GameUI_Easy", "Dễ" },
	{ "GameUI_EnableVoice", "Bật giọng nói" },
	{ "GameUI_EstablishingConnection", "Đang kết nối" },
	{ "GameUI_ForceGameRestart", "Cần khởi động lại game để áp dụng" },
	{ "GameUI_Game", "Trò chơi" },
	{ "GameUI_GameMenu_ChangeGame", "Đổi game" },
	{ "GameUI_GameMenu_CreateServer", "Tạo máy chủ" },
	{ "GameUI_GameMenu_Customize", "Tùy chỉnh" },
	{ "GameUI_GameMenu_Disconnect", "Ngắt kết nối" },
	{ "GameUI_GameMenu_FindServers", "Tìm máy chủ" },
	{ "GameUI_GameMenu_LoadGame", "Tải game" },
	{ "GameUI_GameMenu_NewGame", "Game mới" },
	{ "GameUI_GameMenu_Options", "Tùy chọn" },
	{ "GameUI_GameMenu_PlayerList", "Danh sách người chơi" },
	{ "GameUI_GameMenu_Quit", "Thoát" },
	{ "GameUI_GameMenu_ResumeGame", "Tiếp tục" },
	{ "GameUI_GameMenu_SaveGame", "Lưu game" },
	{ "GameUI_Gamma", "Gamma" },
	{ "GameUI_HEVSuitVolume", "Âm lượng bộ giáp HEV" },
	{ "GameUI_Hard", "Khó" },
	{ "GameUI_HighModels", "Mô hình chất lượng cao" },
	{ "GameUI_Joystick", "Tay cầm" },
	{ "GameUI_JoystickLabel", "Dùng tay cầm" },
	{ "GameUI_KeyButton", "Phím" },
	{ "GameUI_KeyboardSettingsText", "Đưa tất cả phím về mặc định?" },
	{ "GameUI_Large", "Lớn" },
	{ "GameUI_Load", "Tải" },
	{ "GameUI_LoadGame", "Tải game" },
	{ "GameUI_LoadGameHelp", "Tải một bản lưu" },
	{ "GameUI_Loading", "Đang tải..." },
	{ "GameUI_MP3Volume", "Âm lượng nhạc" },
	{ "GameUI_Map", "Bản đồ" },
	{ "GameUI_MaxPlayers", "Số người tối đa" },
	{ "GameUI_Medium", "Vừa" },
	{ "GameUI_MouseFilter", "Lọc chuột" },
	{ "GameUI_MouseFilterLabel", "Lọc chuột" },
	{ "GameUI_MouseLook", "Nhìn bằng chuột" },
	{ "GameUI_MouseLookLabel", "Nhìn bằng chuột" },
	{ "GameUI_MouseSensitivity", "Độ nhạy chuột" },
	{ "GameUI_Multiplayer", "Chơi mạng" },
	{ "GameUI_MultiplayerAdvanced", "Nâng cao" },
	{ "GameUI_NewGame", "Game mới" },
	{ "GameUI_OK", "OK" },
	{ "GameUI_Options", "Tùy chọn" },
	{ "GameUI_ParseServerInfo", "Đang đọc thông tin máy chủ" },
	{ "GameUI_Password", "Mật khẩu" },
	{ "GameUI_PasswordPrompt", "Máy chủ này cần mật khẩu" },
	{ "GameUI_PlayGame_Alt", "Chơi" },
	{ "GameUI_PlayerName", "Tên người chơi" },
	{ "GameUI_PrecachingResources", "Đang tải tài nguyên" },
	{ "GameUI_Quit", "Thoát" },
	{ "GameUI_QuitConfirmationText", "Bạn có chắc muốn thoát game?" },
	{ "GameUI_QuitConfirmationTitle", "Thoát game" },
	{ "GameUI_RandomMap", "< Bản đồ ngẫu nhiên >" },
	{ "GameUI_RawInput", "Đầu vào thô" },
	{ "GameUI_RawInputLabel", "Đầu vào thô" },
	{ "GameUI_Renderer", "Bộ dựng hình" },
	{ "GameUI_Resolution", "Độ phân giải" },
	{ "GameUI_ReverseMouse", "Đảo chuột" },
	{ "GameUI_ReverseMouseLabel", "Đảo chuột" },
	{ "GameUI_Save", "Lưu" },
	{ "GameUI_SaveGame", "Lưu game" },
	{ "GameUI_SaveGameHelp", "Lưu game hiện tại" },
	{ "GameUI_SaveGame_Current", "Hiện tại" },
	{ "GameUI_SaveGame_New", "Mới" },
	{ "GameUI_SaveGame_NewSavedGame", "Bản lưu mới" },
	{ "GameUI_ServerName", "Tên máy chủ" },
	{ "GameUI_Small", "Nhỏ" },
	{ "GameUI_SoundEffectVolume", "Âm lượng hiệu ứng" },
	{ "GameUI_SpraypaintImage", "Hình phun sơn" },
	{ "GameUI_StartingServer", "Đang khởi động máy chủ" },
	{ "GameUI_Time", "Thời gian" },
	{ "GameUI_TrainingRoom", "Phòng tập" },
	{ "GameUI_Translucent", "Trong suốt" },
	{ "GameUI_Type", "Loại" },
	{ "GameUI_UseDefaults", "Dùng mặc định" },
	{ "GameUI_VSync", "Đồng bộ dọc" },
	{ "GameUI_Video", "Hình ảnh" },
	{ "GameUI_VoiceReceiveVolume", "Âm lượng nghe" },
	{ "GameUI_VoiceTransmitVolume", "Âm lượng nói" },
	{ "Cstrike_Join_Team", "Chọn phe" },
	{ "Cstrike_Join_Class", "Chọn nhân vật" },
	{ "Cstrike_Terrorist_Forces", "Khủng bố" },
	{ "Cstrike_CT_Forces", "Chống khủng bố" },
	{ "Cstrike_VIP_Team", "VIP" },
	{ "Cstrike_Team_AutoAssign", "Tự chọn" },
	{ "Cstrike_Auto_Select", "Tự chọn" },
	{ "Cstrike_Menu_Spectate", "Xem" },
	{ "Cstrike_Cancel", "Hủy" },
	{ "Cstrike_Buy_Menu", "Mua đồ" },
	{ "Cstrike_Select_Category", "Chọn loại" },
	{ "Cstrike_Pistols", "Súng lục" },
	{ "Cstrike_Shotguns", "Shotgun" },
	{ "Cstrike_SubMachineGuns", "Tiểu liên" },
	{ "Cstrike_Rifles", "Súng trường" },
	{ "Cstrike_MachineGuns", "Súng máy" },
	{ "Cstrike_Prim_Ammo", "Đạn súng chính" },
	{ "Cstrike_Sec_Ammo", "Đạn súng phụ" },
	{ "Cstrike_Equipment", "Trang bị" },
	{ "Cstrike_BuyMenuAutobuy", "Tự mua" },
	{ "Cstrike_BuyMenuRebuy", "Mua lại" },
	{ "< Random Map >", "< Bản đồ ngẫu nhiên >" },
	{ "1 bot", "1 bot" },
	{ "2 bots", "2 bot" },
	{ "4 bots", "4 bot" },
	{ "6 bots", "6 bot" },
	{ "8 bots", "8 bot" },
	{ "10 bots", "10 bot" },
	{ "12 bots", "12 bot" },
	{ "16 bots", "16 bot" },
	{ "20 bots", "20 bot" },
	{ "24 bots", "24 bot" },
	{ "31 bots", "31 bot" },
	{ "1 min", "1 phút" },
	{ "10 min", "10 phút" },
	{ "15 min", "15 phút" },
	{ "20 min", "20 phút" },
	{ "25 min", "25 phút" },
	{ "30 min", "30 phút" },
	{ "45 min", "45 phút" },
	{ "60 min", "60 phút" },
	{ "3 sec", "3 giây" },
	{ "6 sec", "6 giây" },
	{ "10 sec", "10 giây" },
	{ "15 sec", "15 giây" },
	{ "25 sec", "25 giây" },
	{ "30 sec", "30 giây" },
	{ "35 sec", "35 giây" },
	{ "45 sec", "45 giây" },
	{ "60 sec", "60 giây" },
	{ "90 sec", "90 giây" },
	{ "Action", "Hành động" },
	{ "Advanced Options", "Tùy chọn nâng cao" },
	{ "Advanced Settings", "Cài đặt nâng cao" },
	{ "Advanced...", "Nâng cao..." },
	{ "Allow downloads", "Cho phép tải về" },
	{ "Allow flashlight", "Cho dùng đèn pin" },
	{ "Allow grenades", "Cho dùng lựu đạn" },
	{ "Allow machine guns", "Cho dùng súng máy" },
	{ "Allow shotguns", "Cho dùng shotgun" },
	{ "Allow sniper rifles", "Cho dùng súng bắn tỉa" },
	{ "Allow spectators", "Cho phép người xem" },
	{ "Alternate", "Phím phụ" },
	{ "Any team", "Phe bất kỳ" },
	{ "Apply", "Áp dụng" },
	{ "Are you sure you want to quit?", "Bạn có chắc muốn thoát?" },
	{ "Audio", "Âm thanh" },
	{ "Auto size", "Tự động" },
	{ "Auto team balance", "Tự cân bằng phe" },
	{ "Auto-aim", "Tự ngắm" },
	{ "Auto-help", "Tự trợ giúp" },
	{ "Auto-switch to new weapon", "Tự đổi sang súng mới nhặt" },
	{ "Avoid screen notch", "Tránh tai thỏ màn hình" },
	{ "Blue", "Lam" },
	{ "Bots", "Bot" },
	{ "Bots join", "Bot vào phe" },
	{ "Bots let humans do objectives", "Bot nhường người làm nhiệm vụ" },
	{ "Brightness", "Độ sáng" },
	{ "Brown", "Nâu" },
	{ "Buy time", "Thời gian mua" },
	{ "C4 timer", "Hẹn giờ C4" },
	{ "Cancel", "Hủy" },
	{ "Center player names", "Tên người chơi ở giữa" },
	{ "Change Game", "Đổi game" },
	{ "Clear key", "Xóa phím" },
	{ "Color: only for 8-bit BMP sprays", "Màu: chỉ cho hình BMP 8-bit" },
	{ "Console", "Console" },
	{ "Counter-Terrorists", "Chống khủng bố" },
	{ "Create Server", "Tạo máy chủ" },
	{ "Crosshair appearance", "Kiểu tâm ngắm" },
	{ "Crosshair...", "Tâm ngắm..." },
	{ "Customize", "Tùy chỉnh" },
	{ "Dark gray", "Xám đậm" },
	{ "Default", "Mặc định" },
	{ "Difficulty", "Độ khó" },
	{ "Disconnect", "Ngắt kết nối" },
	{ "Easy", "Dễ" },
	{ "Edit key", "Sửa phím" },
	{ "Edit layout...", "Sửa bố cục..." },
	{ "Enable voice in this mod", "Bật giọng nói trong mod này" },
	{ "Expert", "Chuyên gia" },
	{ "Fill", "Lấp đầy" },
	{ "Find Servers", "Tìm máy chủ" },
	{ "Footsteps", "Tiếng bước chân" },
	{ "Forward zone", "Vùng tiến" },
	{ "Freeze time", "Thời gian đứng yên" },
	{ "Friendly fire off", "Tắt bắn đồng đội" },
	{ "Game", "Trò chơi" },
	{ "Game Options", "Tùy chọn game" },
	{ "Gamepad", "Tay cầm" },
	{ "Gamma", "Gamma" },
	{ "Green", "Lục" },
	{ "HEV suit volume", "Âm lượng bộ giáp HEV" },
	{ "Hard", "Khó" },
	{ "High quality models", "Mô hình chất lượng cao" },
	{ "Input devices...", "Thiết bị nhập..." },
	{ "Joystick...", "Tay cầm..." },
	{ "Key", "Phím" },
	{ "Keyboard", "Bàn phím" },
	{ "LAN Servers", "Máy chủ LAN" },
	{ "LAN game only", "Chỉ chơi LAN" },
	{ "Large", "Lớn" },
	{ "Left-handed weapons", "Cầm súng tay trái" },
	{ "Light blue", "Lam nhạt" },
	{ "Light gray", "Xám nhạt" },
	{ "Load Game", "Tải game" },
	{ "Loading...", "Đang tải..." },
	{ "Look acceleration", "Gia tốc nhìn" },
	{ "Map", "Bản đồ" },
	{ "Match", "Bằng người" },
	{ "Max. players", "Số người tối đa" },
	{ "Max. rounds", "Số hiệp tối đa" },
	{ "Medium", "Vừa" },
	{ "Minimal", "Tối thiểu" },
	{ "More options...", "Thêm tùy chọn..." },
	{ "More...", "Thêm..." },
	{ "Mouse", "Chuột" },
	{ "Mouse filter", "Lọc chuột" },
	{ "Mouse sensitivity", "Độ nhạy chuột" },
	{ "Multiplayer", "Chơi mạng" },
	{ "Music volume", "Âm lượng nhạc" },
	{ "New Game", "Game mới" },
	{ "No bots", "Không bot" },
	{ "No limit", "Không giới hạn" },
	{ "No maps found (maps.lst).", "Không tìm thấy bản đồ (maps.lst)." },
	{ "No player models found", "Không tìm thấy mô hình nhân vật" },
	{ "No sprays found in logos/", "Không có hình phun sơn trong logos/" },
	{ "None", "Không" },
	{ "Normal", "Bình thường" },
	{ "Number of bots", "Số bot" },
	{ "Off", "Tắt" },
	{ "Options", "Tùy chọn" },
	{ "Orange", "Cam" },
	{ "Password", "Mật khẩu" },
	{ "Player List", "Danh sách người chơi" },
	{ "Player Setup", "Nhân vật" },
	{ "Player model", "Mô hình nhân vật" },
	{ "Player name", "Tên người chơi" },
	{ "Press a key or button (ESC = cancel)", "Bấm một phím hoặc nút (ESC = hủy)" },
	{ "Profiles...", "Hồ sơ..." },
	{ "Punish team killers", "Phạt bắn đồng đội" },
	{ "Quit", "Thoát" },
	{ "Quit Game", "Thoát game" },
	{ "Quota mode", "Kiểu số lượng bot" },
	{ "Radio chatter", "Nói radio" },
	{ "Radio only", "Chỉ radio" },
	{ "Raw input", "Đầu vào thô" },
	{ "Red", "Đỏ" },
	{ "Renderer (restart to apply)", "Bộ dựng hình (khởi động lại để áp dụng)" },
	{ "Restore the default key bindings?", "Đưa các phím về mặc định?" },
	{ "Resume Game", "Tiếp tục" },
	{ "Reverse mouse", "Đảo chuột" },
	{ "Round time", "Thời gian hiệp" },
	{ "Rules for the next game. The server reads them when the map starts.", "Luật cho game tiếp theo. Máy chủ đọc khi bản đồ bắt đầu." },
	{ "Save / Load", "Lưu / Tải" },
	{ "Save Game", "Lưu game" },
	{ "Server", "Máy chủ" },
	{ "Server name", "Tên máy chủ" },
	{ "Servers", "Máy chủ" },
	{ "Settings of the built-in bots (bot_* cvars).", "Cài đặt bot có sẵn (cvar bot_*)." },
	{ "Show FPS", "Hiện FPS" },
	{ "Show crosshair", "Hiện tâm ngắm" },
	{ "Show grid in editor", "Hiện lưới khi sửa" },
	{ "Side zone", "Vùng ngang" },
	{ "Small", "Nhỏ" },
	{ "Sound effect volume", "Âm lượng hiệu ứng" },
	{ "Spray paint image", "Hình phun sơn" },
	{ "Start", "Bắt đầu" },
	{ "Start money", "Tiền khởi đầu" },
	{ "Starting a new game will exit the current game.", "Bắt đầu game mới sẽ thoát game hiện tại." },
	{ "Terrorists", "Khủng bố" },
	{ "The spray is saved when you press OK or Apply. In Counter-Strike the server picks the player model from your team and class.", "Hình phun sơn được lưu khi bấm OK hoặc Áp dụng. Trong Counter-Strike, máy chủ chọn mô hình nhân vật theo phe và lớp của bạn." },
	{ "Time limit", "Giới hạn thời gian" },
	{ "Touch Buttons", "Nút cảm ứng" },
	{ "Touch Options", "Tùy chọn cảm ứng" },
	{ "Touch buttons...", "Nút cảm ứng..." },
	{ "Translucent", "Trong suốt" },
	{ "Uses the Opus codec: open, royalty-free, highly versatile audio codec.", "Dùng codec Opus: mở, miễn phí bản quyền, rất linh hoạt." },
	{ "Use defaults", "Dùng mặc định" },
	{ "Vertical sync", "Đồng bộ dọc" },
	{ "Video", "Hình ảnh" },
	{ "Video Modes", "Chế độ hình" },
	{ "Video Options", "Tùy chọn hình ảnh" },
	{ "Voice", "Giọng nói" },
	{ "Voice receive volume", "Âm lượng nghe" },
	{ "Voice transmit volume", "Âm lượng nói" },
	{ "White", "Trắng" },
	{ "Language", "Ngôn ngữ" },
	{ "Main menu size", "Cỡ menu chính" },
	{ "Window size", "Cỡ cửa sổ" },
	{ "Downloading from the server:", "Đang tải dữ liệu từ máy chủ:" },
	{ "Receiving data from the server", "Đang nhận dữ liệu từ máy chủ" },
	{ "Waiting for the server", "Đang chờ máy chủ" },
	{ "Yellow", "Vàng" },
	{ "Language (restart the game to apply)", "Ngôn ngữ (khởi động lại game để áp dụng)" },
	{ "Player", "Người chơi" }, // [nametags]
	{ "Auto-join this team and character when the game starts", "Tự vào đội và nhân vật này khi bắt đầu game" }, // [nametags]
	{ "Your team and character when the game starts.", "Đội và nhân vật của bạn khi bắt đầu game." }, // [nametags]
	{ "Team", "Đội" }, // [nametags]
	{ "Auto-select", "Tự chọn" }, // [nametags]
	{ "Terrorist", "Khủng bố" }, // [nametags]
	{ "Counter-Terrorist", "Chống khủng bố" }, // [nametags]
	{ "Spectator", "Người xem" }, // [nametags]
	{ "Character", "Nhân vật" }, // [nametags]
	{ "Character (not used by spectators)", "Nhân vật (người xem không cần)" }, // [nametags]
	{ "Character (auto team: the same place in the list of CT)", "Nhân vật (đội tự chọn: nếu vào CT thì lấy nhân vật cùng vị trí)" }, // [nametags]
	{ "Random", "Ngẫu nhiên" }, // [nametags]
	{ "Select this character", "Chọn nhân vật này" }, // [nametags]
	{ "Join this team", "Vào đội này" }, // [nametags]
	{ "Members", "Thành viên" }, // [nametags]
	{ "Buy", "Mua" }, // [nametags]
	{ "Choose a category", "Chọn một loại vũ khí bên trái" }, // [nametags]
	{ "Damage", "Sát thương" }, // [nametags]
	{ "Fire rate", "Tốc độ bắn" }, // [nametags]
	{ "Accuracy", "Độ chính xác" }, // [nametags]
	{ "Mobility", "Di chuyển" }, // [nametags]
	{ "Chinese", "Tiếng Trung" }, // [cs16-zh] language list
	{ "Game mode", "Chế độ chơi" }, // [gamemodes]
	{ "Mode", "Chế độ" }, // [gamemodes]
	{ "Frag limit", "Số mạng để thắng" }, // [gamemodes]
	{ "Respawn delay", "Hồi sinh sau" }, // [gamemodes]
	{ "Spawn protection", "Bất tử khi hồi sinh" }, // [gamemodes]
	{ "Weapons", "Vũ khí" }, // [gamemodes]
	{ "Play as", "Kiểu chơi" }, // [gamemodes]
	{ "Run speed", "Tốc độ chạy" }, // [gamemodes]
	{ "Random spawn", "Hồi sinh ngẫu nhiên" }, // [gamemodes]
	{ "Gun changes", "Đổi súng" }, // [gamemodes]
	{ "Bot type", "Loại bot" }, // [gamemodes]
	{ "Classic", "Cổ điển" }, // [gamemodes]
	{ "Team Deathmatch", "Đấu đội (TDM)" }, // [gamemodes]
	{ "Deathmatch", "Đấu tự do (DM)" }, // [gamemodes]
	{ "Gun Random", "Súng ngẫu nhiên" }, // [gamemodes]
	{ "Knife", "Chỉ dùng dao" }, // [gamemodes]
	{ "1 sec", "1 giây" }, // [gamemodes]
	{ "2 sec", "2 giây" }, // [gamemodes]
	{ "5 sec", "5 giây" }, // [gamemodes]
	{ "Free", "Miễn phí" }, // [gamemodes]
	{ "Paid ($)", "Có phí ($)" }, // [gamemodes]
	{ "Teams (T vs CT)", "Theo đội (T vs CT)" }, // [gamemodes]
	{ "Free for all", "Tự do (mỗi người một phe)" }, // [gamemodes]
	{ "Fast", "Nhanh" }, // [gamemodes]
	{ "Very fast", "Rất nhanh" }, // [gamemodes]
	{ "On", "Bật" }, // [gamemodes]
	{ "Every spawn", "Mỗi lần hồi sinh" }, // [gamemodes]
	{ "Every kill", "Mỗi lần hạ địch" }, // [gamemodes]
	{ "ZBot (CS bot)", "ZBot (bot CS)" }, // [gamemodes]
	{ "YaPB", "YaPB" }, // [gamemodes]
	{ "Original rules: bomb / hostage rounds.", "Luật gốc: đặt bom / giải cứu con tin theo hiệp." }, // [gamemodes]
	{ "Round time, money... are in the Game tab.", "Thời gian hiệp, tiền... chỉnh ở tab Trò chơi." }, // [gamemodes]
	{ "Free: always $16000, buy anywhere.", "Miễn phí: luôn có $16000, mua ở mọi nơi." }, // [gamemodes]
	{ "Plugin mode (AMX Mod X), played on the classic rules.", "Chế độ plugin (AMX Mod X), chạy trên nền Cổ điển." }, // [pluginmodes]
	{ "No plugins-mode.ini file: this mode will not load.", "Thiếu plugins-mode.ini: chế độ sẽ không chạy." }, // [pluginmodes]
	{ "Customize crosshair", "Tùy chỉnh tâm ngắm" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Customize crosshair...", "Tùy chỉnh tâm ngắm..." }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Shape", "Hình dạng" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Color", "Màu sắc" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Movement", "Chuyển động" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Classic CS 1.6 crosshair", "Tâm CS 1.6 cổ điển" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Custom crosshair", "Tâm tùy chỉnh" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Cross", "Dấu cộng" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "T shape", "Chữ T" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "X shape", "Chữ X" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "No lines", "Không có vạch" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Dark wall", "Tường tối" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Sand wall", "Tường cát" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Bright wall", "Tường sáng" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Night", "Ban đêm" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Lines", "Kiểu vạch" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Center dot", "Chấm giữa" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Line length", "Độ dài vạch" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Gap", "Khoảng hở" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Thickness", "Độ dày" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Black outline", "Viền đen" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Circle radius", "Vòng tròn" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Dot size", "Cỡ chấm" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Circle, X shape and dot size need the new client library.", "Vòng tròn, chữ X và cỡ chấm cần thư viện client mới." }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Quick colors", "Màu có sẵn" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Opacity", "Độ đậm" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Glow (add to the background)", "Phát sáng (cộng vào nền)" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Spread while shooting (0 = never moves)", "Nở khi bắn (0 = đứng yên)" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Also spread when running and jumping", "Nở cả khi chạy và nhảy" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Each weapon has its own gap", "Mỗi súng một khoảng hở riêng" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "The preview shows the crosshair while standing still.", "Ảnh xem trước là tâm khi đứng yên." }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Spread when moving and shooting", "Nở khi di chuyển và bắn" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Tap a style below to switch to the custom crosshair.", "Chạm một kiểu bên dưới để chuyển sang tâm tùy chỉnh." }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Background", "Nền" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Ready-made styles", "Kiểu có sẵn" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Defaults", "Mặc định" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Customize touch buttons", "Tùy chỉnh nút cảm ứng" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Choose a touch layout", "Chọn bộ nút cảm ứng" }, // [cs16-touchmenu]
	{ "Choose a touch layout...", "Chọn bộ nút cảm ứng..." }, // [cs16-touchmenu]
	{ "Ready-made", "Có sẵn" }, // [cs16-touchmenu]
	{ "My profiles", "Hồ sơ của tôi" }, // [cs16-touchmenu]
	{ "Default profile", "Hồ sơ mặc định" }, // [cs16-touchmenu]
	{ "Phone (ahsim)", "Điện thoại (ahsim)" }, // [cs16-touchmenu]
	{ "Phone (poverony)", "Điện thoại (poverony)" }, // [cs16-touchmenu]
	{ "PS Vita (hardware buttons)", "PS Vita (dùng phím cứng)" }, // [cs16-touchmenu]
	{ "Phone (swank)", "Điện thoại (swank)" }, // [cs16-touchmenu]
	{ "Tablet (poverony)", "Máy tính bảng (poverony)" }, // [cs16-touchmenu]
	{ "The new touch layout is in use.", "Đã dùng bộ nút cảm ứng mới." }, // [cs16-touchmenu]
	{ "Edit...", "Sửa..." }, // [cs16-touchmenu]
	{ "Type a name for the profile first.", "Hãy nhập tên hồ sơ trước." }, // [cs16-touchmenu]
	{ "This profile exists already. Replace it?", "Hồ sơ này đã có. Thay thế nó?" }, // [cs16-touchmenu]
	{ "Tap to go back", "Chạm để quay lại" }, // [cs16-touchmenu]
	{ "In use", "Đang dùng" }, // [cs16-touchmenu]
	{ "No layouts were found.", "Không tìm thấy bộ nút nào." }, // [cs16-touchmenu]
	{ "Keep my skill buttons (kick, slide, iron sight...)", "Giữ nút kỹ năng của tôi (đá, trượt, ngắm...)" }, // [cs16-touchmenu]
	{ "Keep my look speed", "Giữ độ nhạy xoay của tôi" }, // [cs16-touchmenu]
	{ "Save the current buttons as:", "Lưu các nút hiện tại thành:" }, // [cs16-touchmenu]
	{ "View full screen", "Xem toàn màn hình" }, // [cs16-touchmenu]
	{ "Use", "Dùng" }, // [cs16-touchmenu]
	{ "Close", "Đóng" }, // [cs16-touchmenu]
	{ "The touch buttons could not be read.", "Không đọc được các nút cảm ứng." }, // [cs16-touchmenu]
	{ "More", "Khác" }, // [cs16-touchmenu]
	{ "Picture", "Ảnh" }, // [cs16-touchmenu]
	{ "Only in multiplayer", "Chỉ khi chơi mạng" }, // [cs16-touchmenu]
	{ "Only in single player", "Chỉ khi chơi đơn" }, // [cs16-touchmenu]
	{ "Bright (additive)", "Sáng (cộng màu)" }, // [cs16-touchmenu]
	{ "Analog stick (_joy)", "Cần analog (_joy)" }, // [cs16-touchmenu]
	{ "Grid lines", "Số ô lưới" }, // [cs16-touchmenu]
	{ "Default buttons", "Nút mặc định" }, // [cs16-touchmenu]
	{ "Replace all buttons with the default ones? You can still undo it.", "Thay tất cả nút bằng nút mặc định? Bạn vẫn có thể lùi lại." }, // [cs16-touchmenu]
	{ "Gyroscope...", "Con quay..." }, // [cs16-touchmenu]
	{ "Reset sensitivity", "Đặt lại độ nhạy" }, // [cs16-touchmenu]
	{ "Nothing to copy", "Không có gì để sao chép" }, // [cs16-console]
	{ "Lines copied: %d", "Đã sao chép %d dòng" }, // [cs16-console]
	{ "This device does not allow copying", "Thiết bị này không cho sao chép" }, // [cs16-console]
	{ "No matching lines", "Không có dòng nào khớp" }, // [cs16-console]
	{ "Waiting for console text...", "Đang chờ chữ từ console..." }, // [cs16-console]
	{ "The game console can't be read on this device", "Không đọc được console gốc trên máy này" }, // [cs16-console]
	{ "Type a command...", "Nhập lệnh..." }, // [cs16-console]
	{ "Send", "Gửi" }, // [cs16-console]
	{ "Clear log", "Xóa log" }, // [cs16-console]
	{ "Copy line", "Chép dòng" }, // [cs16-console]
	{ "Text size:", "Cỡ chữ:" }, // [cs16-console]
	{ "Style", "Kiểu" }, // [cs16-console]
	{ "Clear", "Xóa" }, // [cs16-console]
	{ "Style A: rounded window", "Kiểu A: cửa sổ bo tròn" }, // [cs16-console]
	{ "Style B: drop-down", "Kiểu B: thả từ trên xuống" }, // [cs16-console]
	{ "Style C: side buttons", "Kiểu C: thanh nút bên phải" }, // [cs16-console]
	{ "Copy text", "Sao chép" }, // [cs16-console]
	{ "Customize touch buttons...", "Tùy chỉnh nút cảm ứng..." }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Position", "Vị trí" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Look", "Hiển thị" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Layout", "Bố cục" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Choose a button", "Chọn một nút" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Hide panel", "Ẩn bảng" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Show panel", "Hiện bảng" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Look area", "Vùng xoay nhìn" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Walk area", "Vùng di chuyển" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Move a little", "Dịch từng chút" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Hide this button", "Ẩn nút này" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Lock the position", "Khóa vị trí" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Snap to the grid", "Bám theo lưới" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Use for all", "Áp dụng tất cả" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "What the button does", "Nút dùng để làm gì" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Or write a console command", "Hoặc nhập lệnh console" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Tap once to hold, tap again to release", "Chạm để giữ, chạm lần nữa để thả" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Slower aiming while pressed", "Xoay chậm hơn khi đang bấm" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Ready-made layouts and your profiles", "Bố cục có sẵn và hồ sơ của bạn" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Load", "Tải" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Replace all buttons with this layout? You can still undo it.", "Thay toàn bộ nút bằng bố cục này? Bạn vẫn có thể hoàn tác." }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Size of all buttons", "Cỡ của tất cả nút" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Opacity of all buttons", "Độ đậm của tất cả nút" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Swap left and right", "Đảo trái phải" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Show hidden buttons", "Hiện các nút ẩn" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Tap a button on the screen to select it. Drag it to move it, drag the square at its corner to change its size.", "Chạm một nút trên màn hình để chọn. Kéo nút để di chuyển, kéo ô vuông ở góc để đổi cỡ." }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Add", "Thêm" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Copy", "Chép" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Undo", "Lùi lại" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Buttons:", "Số nút:" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Save", "Lưu" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Save the changes?", "Lưu các thay đổi?" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Don't save", "Không lưu" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "This layout has no buttons.", "Bố cục này không có nút nào." }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Fire", "Bắn" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Second fire / zoom", "Bắn phụ / ngắm" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Iron sight", "Ngắm tâm ruồi" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Reload", "Nạp đạn" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Jump", "Nhảy" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Duck (hold)", "Ngồi (giữ)" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Duck (tap on / off)", "Ngồi (chạm bật / tắt)" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Walk slowly", "Đi chậm" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Use / open door", "Dùng / mở cửa" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Drop weapon", "Vứt súng" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Primary weapon", "Súng chính" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Pistol", "Súng lục" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Grenades", "Lựu đạn" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "C4 bomb", "Bom C4" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Last weapon", "Súng vừa dùng" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Next weapon", "Súng kế tiếp" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Previous weapon", "Súng trước đó" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Kick", "Đá chân" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Gun shove", "Vẩy súng" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Slide", "Trượt" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Teleport gate", "Cổng dịch chuyển" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Wall portal", "Cổng trên tường" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Third person camera", "Góc nhìn thứ ba" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Gyroscope (hold)", "Con quay (giữ)" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Flashlight", "Đèn pin" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Night vision", "Kính nhìn đêm" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Spray logo", "Xịt logo" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Voice chat", "Nói chuyện" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Chat to everyone", "Chat tất cả" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Chat to team", "Chat đồng đội" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Radio", "Radio" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Scoreboard", "Bảng điểm" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Change team", "Đổi đội" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Bot menu", "Menu bot" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Command menu", "Menu lệnh" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Game menu", "Menu game" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Edit touch buttons", "Chỉnh nút cảm ứng" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Walk joystick", "Cần di chuyển" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	{ "Direction pad", "Nút bốn hướng" }, // [cs16-xhairmenu] / [cs16-touchmenu]
	// [cs16-studio] map builder
	{ "Block size: 1", "Cỡ khối: 1" },
	{ "Block size: 0.5", "Cỡ khối: 0,5" },
	{ "Blocks of half the size, also stairs and slopes. Break takes away a small piece", "Khối nhỏ bằng một nửa, có cả cầu thang và dốc. Phá sẽ lấy đi từng mẩu nhỏ" },
	{ "This block has no small size, choose another one", "Khối này không có cỡ nhỏ, hãy chọn khối khác" },
	{ "Too many different small blocks on this map", "Map này có quá nhiều kiểu khối nhỏ khác nhau" },
	{ "There is not enough room: a door needs 2 free blocks in width", "Không đủ chỗ: cửa cần rộng 2 khối trống" },
	{ "Doors open when somebody walks against them, and close by themselves.", "Cửa mở khi có người đi vào, hoặc bấm nút dùng (E), rồi tự đóng lại." },
	{ "High grass hides a player. Put more of it on top to make it higher.", "Cỏ rất cao che được người. Đặt chồng thêm để cỏ cao hơn." },
	{ "Wooden door", "Cửa gỗ" },
	{ "Iron door", "Cửa sắt kéo" },
	{ "High grass", "Cỏ rất cao" },
	{ "1 or 0.5", "1 hoặc 0,5" },
	{ "Rename", "Đổi tên" },
	{ "Build map", "Xây map" },
	{ "Build a map with blocks,\nsave it and play with bots", "Tự xây map bằng các khối,\nlưu lại và chơi với bot" },
	{ "My maps", "Map của tôi" },
	{ "New map", "Tạo map mới" },
	{ "Edit map", "Sửa map" },
	{ "Duplicate", "Nhân bản" },
	{ "Rename map", "Đổi tên map" },
	{ "Create map", "Tạo map" },
	{ "Map name", "Tên map" },
	{ "Ground", "Nền bắt đầu" },
	{ "Sky", "Bầu trời" },
	{ "My map", "Map của tôi 1" },
	{ "Small (32 x 32)", "Nhỏ (32 x 32)" },
	{ "Medium (48 x 48)", "Vừa (48 x 48)" },
	{ "Unlimited (grows)", "Vô hạn (tự mở rộng)" },
	{ "Unlimited", "Vô hạn" },
	{ "Fixed", "Cố định" },
	{ "Map size", "Cỡ map" },
	{ "The map grows by itself when you come near its side", "Map tự rộng thêm khi bạn đến gần mép" },
	{ "This is the end of the world of the game: the map cannot grow further here", "Đã tới giới hạn của game, phía này không mở rộng thêm được nữa" },
	{ "The map is too big for large blocks", "Map quá rộng, không dùng được khối lớn" },
	{ "Large (64 x 64)", "Lớn (64 x 64)" },
	{ "Flat grass", "Đồng cỏ phẳng" },
	{ "Flat desert", "Sa mạc phẳng" },
	{ "Hills", "Đồi cỏ" },
	{ "Island", "Đảo" },
	{ "Sample: fort", "Mẫu: pháo đài" },
	{ "Day", "Ban ngày" },
	{ "Dusk", "Hoàng hôn" },
	{ "The map is kept in maps/studio. It is not shown in the list of Create Server. Large maps need a stronger phone.", "Map được lưu riêng trong thư mục maps/studio, không hiện trong danh sách Create Server. Map lớn cần máy mạnh hơn." },
	{ "No map yet. Make one on the other page.", "Chưa có map nào. Hãy tạo ở trang bên cạnh." },
	{ "Delete this map? It cannot be brought back.", "Xóa map này? Không lấy lại được." },
	{ "Making the map, please wait...", "Đang tạo map, chờ một chút..." },
	{ "The map could not be opened.", "Không mở được map này." },
	{ "The map could not be started. It needs solid blocks to stand on.", "Không chạy được map. Map cần có khối cứng để đứng." },
	{ "The map could not be saved (storage full or not writable)", "Không lưu được map (bộ nhớ đầy hoặc không ghi được)" },
	{ "blocks", "khối" },
	{ "Redo", "Làm lại" },
	{ "Settings", "Cài đặt" },
	{ "Save and play", "Lưu và chơi thử" },
	{ "To menu", "Về menu" },
	{ "Single block", "Từng khối" },
	{ "Fill area", "Tô vùng" },
	{ "Copy area", "Chép vùng" },
	{ "Pick block", "Lấy mẫu" },
	{ "Up", "Lên" },
	{ "Down", "Xuống" },
	{ "Fly: On", "Bay: Bật" },
	{ "Fly: Off", "Bay: Tắt" },
	{ "Place", "Đặt" },
	{ "Break", "Phá" },
	{ "Paste", "Dán" },
	{ "All blocks", "Kho khối" },
	{ "Block store", "Kho khối" },
	{ "All", "Tất cả" },
	{ "Earth and rock", "Đất đá" },
	{ "Building", "Xây dựng" },
	{ "Decoration", "Trang trí" },
	{ "Devices", "Thiết bị" },
	{ "Selected", "Đang chọn" },
	{ "1 block", "1 khối" },
	{ "Solid", "Va chạm" },
	{ "Surface", "Bề mặt" },
	{ "Yes", "Có" },
	{ "No", "Không" },
	{ "Dirt", "Đất" },
	{ "Concrete", "Bê tông" },
	{ "Wood", "Gỗ" },
	{ "Metal", "Kim loại" },
	{ "Tile", "Gạch men" },
	{ "Water", "Nước" },
	{ "Snow", "Tuyết" },
	{ "To the quick bar", "Vào thanh nhanh" },
	{ "Use now", "Dùng ngay" },
	{ "Added to the quick bar", "Đã đưa vào thanh nhanh" },
	{ "Grass block", "Cỏ" },
	{ "Stone blocks", "Đá xếp" },
	{ "Brick", "Gạch" },
	{ "Planks", "Ván gỗ" },
	{ "Wooden crate", "Thùng gỗ" },
	{ "Sandstone", "Đá sa mạc" },
	{ "Sand", "Cát" },
	{ "Tree trunk", "Thân cây" },
	{ "Leaves", "Lá cây" },
	{ "Lamp", "Đèn" },
	{ "Gray brick", "Gạch xám" },
	{ "Water block", "Nước" },
	{ "CT spawn", "Điểm hồi sinh CT" },
	{ "T spawn", "Điểm hồi sinh T" },
	{ "Bomb site A", "Khu đặt bom A" },
	{ "Bomb site B", "Khu đặt bom B" },
	{ "Buy zone", "Vùng mua súng" },
	{ "Ladder block", "Thang leo" },
	{ "Spawn points: one is enough, the others are put around it.", "Điểm hồi sinh: mỗi đội chỉ cần 1 ô, các chỗ khác tự xếp xung quanh." },
	{ "Bomb site: 3 x 3 blocks. Without one there is no bomb on the map.", "Khu đặt bom: 3 x 3 khối. Map không có khu này thì không có bom." },
	{ "Buy zone: 5 x 5 blocks. Without one, players buy where they spawn.", "Vùng mua súng: 5 x 5 khối. Nếu không đặt, mua ở chỗ hồi sinh." },
	{ "Ladder: put it next to a wall, one above the other.", "Thang: đặt sát tường, chồng lên nhau." },
	{ "Flying speed", "Tốc độ bay" },
	{ "Look speed", "Độ nhạy xoay" },
	{ "The new sky and the real shadows are seen when you play the map.", "Bầu trời mới và bóng đổ thật chỉ thấy khi vào chơi map." },
	{ "Save the map before leaving?", "Lưu map trước khi thoát?" },
	{ "Leave the map builder?", "Thoát phần xây map?" },
	{ "Leave", "Thoát" },
	{ "Map saved", "Đã lưu map" },
	{ "Making the map...", "Đang tạo map..." },
	{ "There is no place to stand: put some solid blocks on the map first", "Map chưa có chỗ đứng: hãy đặt vài khối cứng trước" },
	{ "The copy that was saved automatically is open", "Đã mở lại bản tự lưu gần nhất" },
	{ "Hold Place to build a row of blocks", "Giữ nút Đặt để đặt liên tiếp" },
	{ "Place = first corner, then second corner. Break = clear the area", "Đặt = góc 1 rồi góc 2 để tô. Phá = góc 1 rồi góc 2 để xóa vùng" },
	{ "Place = first corner, second corner, then paste. Break = start again", "Đặt = góc 1, góc 2, rồi dán. Phá = chọn lại từ đầu" },
	{ "Place = take the block under the crosshair", "Đặt = lấy khối ở giữa tâm vào thanh nhanh" },
	{ "Copied. Place = paste here", "Đã chép. Bấm Dán để đặt ra chỗ khác" },
	// [cs16-studio] map builder
	{ "Whole block", "Khối vuông" },
	{ "Stairs", "Cầu thang" },
	{ "Slope", "Dốc" },
	{ "Gentle slope", "Dốc thoải" },
	{ "Half block", "Nửa khối" },
	{ "Turn", "Xoay" },
	{ "Block size", "Cỡ khối" },
	{ "Small (fits the players)", "Nhỏ (vừa nhân vật)" },
	{ "Large (first version)", "Lớn (như bản đầu)" },
	{ "Stairs and slopes", "Cầu thang, dốc" },
	{ "Low corner, then high corner: builds the whole stairs or ramp", "Đặt góc thấp rồi góc cao: tự xây cả cầu thang hoặc con dốc" },
	{ "This block has no stairs or slopes, choose another one", "Khối này không có cầu thang và dốc, hãy chọn khối khác" },
	{ "Two blocks long: place the second one behind the first", "Dốc thoải dài 2 khối: đặt khối thứ hai ngay sau khối đầu" },
	{ "It goes up in the direction you look. Turn = another direction", "Dốc lên theo hướng đang nhìn. Bấm Xoay để đổi hướng" },
	{ "Small blocks: doors and halls must be 3 blocks high", "Khối nhỏ: cửa và hầm phải cao 3 khối mới đi qua được" },
	{ "Light", "Ánh sáng" },
	{ "Choose", "Chọn" },
	{ "Automatic", "Tự động" },
	{ "Choose the sky", "Chọn bầu trời" },
	{ "The real shadows are seen when you play the map.", "Bóng đổ thật chỉ hiện khi vào chơi map." },
	{ "Plants", "Cây hoa" },
	{ "< Hide tools", "< Thu gọn" },
	{ "Tools >", "Công cụ >" },
	{ "A part of it does not fit on the map", "Một phần không vừa trong map" },
	{ "Advertising screen", "Màn quảng cáo" },
	{ "Air conditioner", "Cục nóng máy lạnh" },
	{ "Ambulance", "Xe cứu thương" },
	{ "Ancient tree", "Cây cổ thụ" },
	{ "Apartment block", "Chung cư" },
	{ "Apartment window", "Cửa sổ chung cư" },
	{ "Area: flat", "Vùng: nằm ngang" },
	{ "Area: free", "Vùng: tự do" },
	{ "Area: upright", "Vùng: thẳng đứng" },
	{ "Asphalt", "Mặt đường nhựa" },
	{ "Autumn leaves", "Lá mùa thu" },
	{ "Bamboo", "Thân tre" },
	{ "Bamboo grove", "Bụi tre" },
	{ "Barbed wire", "Dây thép gai" },
	{ "Bars and wire join with each other. Players cannot pass, bullets go through.", "Song sắt và lưới tự nối với nhau. Người không qua được, đạn xuyên qua lưới và khe hở." },
	{ "Bench", "Ghế đá" },
	{ "Big cage", "Lồng giam lớn" },
	{ "Birch tree", "Cây bạch dương" },
	{ "Birch trunk", "Thân bạch dương" },
	{ "Black car body", "Vỏ xe đen" },
	{ "Blue car", "Ô tô xanh" },
	{ "Blue car body", "Vỏ xe xanh" },
	{ "Blue container", "Container xanh" },
	{ "Blue neon", "Neon xanh" },
	{ "Blue wall", "Tường xanh dương" },
	{ "Box truck", "Xe tải thùng" },
	{ "Broadleaf tree", "Cây tán rộng" },
	{ "Build with block size 0.5 and slopes for a fine car body.", "Ghép bằng khối cỡ 0.5 và khối dốc để thân xe có nhiều chi tiết." },
	{ "Bulbs of the street lamps and neon give light.", "Đèn đường và neon chiếu sáng xung quanh." },
	{ "Bus", "Xe buýt" },
	{ "Bus stop", "Trạm xe buýt" },
	{ "Cage", "Lồng giam" },
	{ "Cage bars", "Song sắt" },
	{ "Cage door", "Cửa lồng" },
	{ "Cage door: opens when somebody walks against it.", "Cửa lồng: tự mở khi có người đi tới." },
	{ "Car glass", "Kính xe" },
	{ "Cars", "Xe cộ" },
	{ "Cherry tree", "Cây hoa anh đào" },
	{ "City", "Thành phố" },
	{ "Container truck", "Xe container" },
	{ "Containers", "Chồng container" },
	{ "Crossroads", "Ngã tư" },
	{ "Curb", "Bó vỉa" },
	{ "Dark leaves", "Lá xanh đậm" },
	{ "Dead tree", "Cây khô" },
	{ "Fern", "Dương xỉ" },
	{ "Fire hydrant", "Trụ cứu hỏa" },
	{ "Flat area: both corners at the same height, also in the air", "Vùng nằm ngang: hai góc cùng độ cao, tô được cả trên không" },
	{ "Flip", "Lật" },
	{ "Flower bed", "Bồn hoa" },
	{ "Flower meadow", "Thảm cỏ hoa" },
	{ "Fountain", "Đài phun nước" },
	{ "Granite", "Đá hoa cương" },
	{ "Green container", "Container xanh lá" },
	{ "Green wall", "Tường xanh lá" },
	{ "Headlight", "Đèn pha" },
	{ "Houses", "Nhà cửa" },
	{ "Hydrangea", "Cẩm tú cầu" },
	{ "Kiosk", "Quầy hàng" },
	{ "Lavender", "Oải hương" },
	{ "Light leaves", "Lá xanh non" },
	{ "Lily", "Hoa ly" },
	{ "Lit apartment window", "Cửa sổ sáng đèn" },
	{ "Manhole cover", "Nắp cống" },
	{ "Maple tree", "Cây phong" },
	{ "Marigold", "Cúc vạn thọ" },
	{ "Models", "Mô hình" },
	{ "Motorbike", "Xe máy" },
	{ "Mushrooms", "Nấm" },
	{ "Office glass", "Kính văn phòng" },
	{ "Office tower", "Tòa văn phòng" },
	{ "Old tree bark", "Vỏ cây già" },
	{ "Other model", "Mô hình khác" },
	{ "Palm tree", "Cây dừa" },
	{ "Palm trunk", "Thân dừa" },
	{ "Parquet", "Sàn gỗ" },
	{ "Pickup truck", "Xe bán tải" },
	{ "Pine needles", "Lá thông" },
	{ "Pine tree", "Cây thông" },
	{ "Pink neon", "Neon hồng" },
	{ "Pink wall", "Tường hồng" },
	{ "Place = put the model here. Turn it with the buttons on the left", "Đặt = dựng mô hình ở đây. Xoay, lật bằng các nút bên trái" },
	{ "Players and bullets go through plants. High grass hides a player, put more of it on top to make it higher.", "Người và đạn đi xuyên qua cây cỏ. Cỏ cao che được người, đặt chồng lên để cao hơn." },
	{ "Police car", "Xe cảnh sát" },
	{ "Press Turn until it lies the way you want", "Bấm Xoay tới khi khối nằm đúng hướng bạn muốn" },
	{ "Prison yard", "Sân nhà tù" },
	{ "Put away", "Cất mô hình" },
	{ "Put many of them all over the map, at least 8. The game takes one far from the enemies.", "Nên đặt nhiều điểm khắp map, ít nhất 8. Game sẽ chọn điểm ở xa kẻ địch." },
	{ "Radiator grille", "Lưới tản nhiệt" },
	{ "Random spawn: anybody can start here in the modes with random starts (DM, Gun Random).", "Hồi sinh ngẫu nhiên: ai cũng có thể xuất hiện ở đây trong chế độ DM, Gun Random." },
	{ "Ready-made cages are in Models, tab Street and cage.", "Lồng giam dựng sẵn nằm trong Mô hình, mục Đường phố, lồng." },
	{ "Ready-made models", "Mô hình dựng sẵn" },
	{ "Red car", "Ô tô đỏ" },
	{ "Red car body", "Vỏ xe đỏ" },
	{ "Red container", "Container đỏ" },
	{ "Red floor tiles", "Gạch nền đỏ" },
	{ "Red tulips", "Tulip đỏ" },
	{ "Road line", "Vạch kẻ đường" },
	{ "Road lines and crossings are put down in the direction you look. Turn = the other way", "Vạch đường đặt theo hướng bạn nhìn. Xoay = hướng còn lại" },
	{ "Road sign", "Biển báo" },
	{ "Roller shutter", "Cửa cuốn" },
	{ "Round block", "Khối tròn" },
	{ "Rounded corner", "Góc bo tròn" },
	{ "Shop", "Cửa hàng" },
	{ "Sidewalk", "Vỉa hè" },
	{ "Small cage", "Lồng giam nhỏ" },
	{ "Steel plate", "Tấm thép" },
	{ "Steel pole", "Cột thép" },
	{ "Straight road", "Đoạn đường" },
	{ "Street and cage", "Đường phố, lồng" },
	{ "Street lamp", "Đèn đường" },
	{ "Street lamp post", "Cột đèn đường" },
	{ "Sunflower", "Hướng dương" },
	{ "Tail light", "Đèn hậu" },
	{ "Taxi", "Xe taxi" },
	{ "Tiled-roof house", "Nhà mái ngói" },
	{ "Touch a model, then Place puts it on the map. It can be changed afterwards like all blocks.", "Chọn mô hình rồi bấm Đặt để dựng vào map. Sau đó vẫn sửa từng khối như thường." },
	{ "Touch a slot, then a block:", "Bấm ô, rồi bấm khối:" },
	{ "it goes into that slot", "khối vào đúng ô đó" },
	{ "Town house", "Nhà ống" },
	{ "Traffic cone", "Cọc tiêu" },
	{ "Traffic light", "Đèn giao thông" },
	{ "Traffic lights", "Cột đèn giao thông" },
	{ "Trash can", "Thùng rác" },
	{ "Trees", "Cây cối" },
	{ "Tyre rubber", "Cao su lốp" },
	{ "Upright area: first corner on the ground, then look up and place the second corner", "Tô thẳng đứng: đặt góc đầu, rồi nhìn lên cao và đặt góc thứ hai" },
	{ "Upright half", "Nửa khối đứng" },
	{ "Upside down", "Lật trên dưới" },
	{ "Vehicles", "Xe cộ" },
	{ "Vines", "Dây leo" },
	{ "Warehouse", "Nhà kho" },
	{ "Wheat", "Lúa mì" },
	{ "Wheel", "Bánh xe" },
	{ "Wheel: half a block thick. Any block can also be round: shape Round block.", "Bánh xe dày nửa khối. Khối nào cũng làm tròn được: chọn hình Khối tròn." },
	{ "White car body", "Vỏ xe trắng" },
	{ "White wall", "Tường trắng" },
	{ "Willow", "Cây liễu" },
	{ "Wire fence", "Lưới thép" },
	{ "Yellow car body", "Vỏ xe vàng" },
	{ "Yellow road line", "Vạch vàng" },
	{ "Yellow tulips", "Tulip vàng" },
	{ "Yellow wall", "Tường vàng" },
	{ "Young tree", "Cây non" },
	{ "Zebra crossing", "Vạch qua đường" },
	{ "Bookshelf", "Giá sách" },
	{ "Hay bale", "Kiện rơm" },
	{ "Mossy stone", "Đá rêu" },
	{ "Painted tiles", "Gạch hoa" },
	{ "Checkered tiles", "Gạch ca rô" },
	{ "Marble", "Đá hoa" },
	{ "Red cloth", "Vải đỏ" },
	{ "Blue cloth", "Vải xanh" },
	{ "Warning stripes", "Sọc cảnh báo" },
	{ "Roof tiles", "Ngói" },
	{ "Sandbags", "Bao cát" },
	{ "Ammo crate", "Thùng đạn" },
	{ "Flower hedge", "Hàng rào hoa" },
	{ "Glass", "Kính" },
	{ "Neon lamp", "Đèn trắng" },
	{ "Wooden fence", "Rào gỗ" },
	{ "Metal railing", "Lan can sắt" },
	{ "Window", "Cửa sổ" },
	{ "Barrel", "Thùng tròn" },
	{ "Cardboard box", "Thùng giấy" },
	{ "Table", "Bàn gỗ" },
	{ "Lantern", "Đèn lồng" },
	{ "Red carpet", "Thảm đỏ" },
	{ "Blue carpet", "Thảm xanh" },
	{ "Roses", "Hoa hồng" },
	{ "Daisies", "Hoa cúc" },
	{ "Tall grass", "Cỏ cao" },
	{ "Bush", "Bụi cây" },
	{ "Reed", "Cây sậy" },
	{ "Water: players can swim in it, and it falls down where its side is open.", "Nước: bơi được, cạnh nào để hở thì nước chảy xuống như thác." },
	{ "Fences, railings and windows join with the blocks next to them.", "Rào, lan can và cửa sổ tự nối với khối bên cạnh." },
	{ "Glass and windows break when they are shot, and are whole again in the next round.", "Kính và cửa sổ bị bắn sẽ vỡ, sang ván mới lại nguyên." },
	{ "Lamps and lanterns light the blocks around them.", "Đèn và đèn lồng chiếu sáng các khối xung quanh." },
	{ "Players and bullets go through plants.", "Người và đạn đi xuyên qua cây hoa." },
	// [cs16-gloves] / [inspect]
	{ "Gloves", "Găng tay" },
	{ "Change gloves...", "Đổi găng tay..." },
	{ "Male hands", "Tay nam" },
	{ "Female hands", "Tay nữ" },
	{ "Glove", "Găng" },
	{ "Usual hands", "Tay gốc" },
	{ "No picture", "Không có ảnh" },
	{ "Inspect weapon", "Xem vũ khí" },
	{ "Inventory", "Inventory" },
	{ "Knife skin", "Dao" },
	{ "Usual knife", "Dao gốc" },
	{ "Guns", "Súng" }, // [gunskin]
	{ "Usual gun", "Súng gốc" }, // [gunskin]
	{ "Show in 3D", "Xem 3D" }, // [gunskin]
	{ "Hide 3D", "Tắt 3D" }, // [gunskin]
	{ "Skin design", "Thiết kế skin" }, // [gunskin]
	{ "Ready patterns", "Mẫu sẵn" }, // [gunskin]
	{ "Stickers", "Sticker" }, // [gunskin]
	{ "Draw", "Vẽ tay" }, // [gunskin]
	{ "Layers", "Các lớp" }, // [gunskin]
	{ "Brush", "Cọ" }, // [gunskin]
	{ "Spray", "Phun sơn" }, // [gunskin]
	{ "Eraser", "Tẩy" }, // [gunskin]
	{ "Pour color", "Đổ màu" }, // [gunskin]
	{ "Take a color from the gun", "Lấy màu trên súng" }, // [gunskin]
	{ "Close without saving the skin?", "Đóng mà không lưu skin?" }, // [gunskin]
	{ "Go on", "Làm tiếp" }, // [gunskin]
	{ "Reading the gun...", "Đang mở model..." }, // [gunskin]
	{ "Save skin", "Lưu skin" }, // [gunskin]
	{ "See from the side", "Xem ngang" }, // [gunskin]
	{ "See in the hand", "Xem trên tay" }, // [gunskin]
	{ "Whole gun", "Toàn bộ" }, // [gunskin]
	{ "Drag: move", "Kéo: dời" }, // [gunskin]
	{ "Drag: turn", "Kéo: xoay" }, // [gunskin]
	{ "Strokes", "Nét vẽ" }, // [gunskin]
	{ "Sticker", "Sticker" }, // [gunskin]
	{ "hidden", "đang ẩn" }, // [gunskin]
	{ "Hue", "Tông màu" }, // [gunskin]
	{ "Strength of the colors", "Độ rực của màu" }, // [gunskin]
	{ "Size of the pattern", "Cỡ hoa văn" }, // [gunskin]
	{ "Keep the usual picture", "Giữ lại màu gốc" }, // [gunskin]
	{ "One color for the whole gun:", "Một màu cho cả súng:" }, // [gunskin]
	{ "+ Your words", "+ Chữ của bạn" }, // [gunskin]
	{ "+ Your picture", "+ Ảnh của bạn" }, // [gunskin]
	{ "Mirror", "Lật ngang" }, // [gunskin]
	{ "Double", "Nhân đôi" }, // [gunskin]
	{ "Tap a sticker to put it on the gun, then drag it to its place.", "Chạm một sticker để gắn lên súng, rồi kéo tới chỗ bạn muốn." }, // [gunskin]
	{ "Guns use one picture for both sides: the other side shows it mirrored.", "Hai bên dùng chung ảnh nên mặt kia sẽ thấy hình bị lật ngược." }, // [gunskin]
	{ "Your words (up to 20 letters):", "Chữ của bạn (tối đa 20 chữ cái):" }, // [gunskin]
	{ "Put it on the gun", "Gắn lên" }, // [gunskin]
	{ "Back", "Quay lại" }, // [gunskin]
	{ "No pictures yet. Copy .png, .tga or .bmp files (up to 2048x2048) to cstrike/models/skin/sticker/ on the phone, then press \"Read again\".", "Chưa có ảnh nào. Chép file .png, .tga hoặc .bmp (tối đa 2048x2048) vào cstrike/models/skin/sticker/ trên điện thoại, rồi bấm \"Đọc lại\"." }, // [gunskin]
	{ "Read again", "Đọc lại" }, // [gunskin]
	{ "Drag on the gun to draw, next to the gun to turn it.", "Kéo trên súng để vẽ, kéo ở ngoài súng để xoay." }, // [gunskin]
	{ "The buttons + and - bring the gun closer for small details.", "Bấm + và - để phóng to, thu nhỏ khi vẽ chi tiết." }, // [gunskin]
	{ "Softness", "Độ mềm" }, // [gunskin]
	{ "Show", "Hiện" }, // [gunskin]
	{ "One down", "Xuống dưới" }, // [gunskin]
	{ "One up", "Lên trên" }, // [gunskin]
	{ "Left is the bottom layer, right is on top.", "Bên trái là lớp dưới cùng, bên phải nằm trên." }, // [gunskin]
	{ "Name of the skin:", "Tên skin:" }, // [gunskin]
	{ "Saving...", "Đang lưu..." }, // [gunskin]
	{ "The skin could not be saved, is the memory full?", "Không lưu được skin, có thể bộ nhớ đã đầy." }, // [gunskin]
	{ "The model of this gun was not found", "Không tìm thấy model này" }, // [gunskin]
	{ "The pictures of this model are in a second file, it cannot be changed", "Ảnh của model này nằm ở file thứ hai nên không sửa được" }, // [gunskin]
	{ "Usual look", "Màu gốc" }, // [gunskin]
	{ "Camouflage", "Rằn ri" }, // [gunskin]
	{ "Tiger", "Vằn hổ" }, // [gunskin]
	{ "Lava", "Dung nham" }, // [gunskin]
	{ "Sunset", "Hoàng hôn" }, // [gunskin]
	{ "Pure gold", "Vàng ròng" }, // [gunskin]
	{ "Cherry blossom", "Hoa anh đào" }, // [gunskin]
	{ "Hexagon", "Lục giác" }, // [gunskin]
	{ "Cracked ice", "Băng nứt" }, // [gunskin]
	{ "One color", "Một màu" }, // [gunskin]
	{ "Another model: put it into models/skin and write it in skin.txt:", "Thêm model khác: chép vào models/skin, ghi tên vào skin.txt:" }, // [gunskin]
	{ "Anime", "Anime" }, // [gunskin]
	{ "Glossy", "Bóng loáng" }, // [gunskin]
	{ "Gold and silver", "Mạ vàng bạc" }, // [gunskin]
	{ "Dreamy purple", "Tím mộng mơ" }, // [gunskin]
	{ "Gemstones", "Đá quý" }, // [gunskin]
	{ "Zombie", "Zombie" }, // [gunskin]
	{ "Speed lines", "Tia tốc độ" }, // [gunskin]
	{ "Manga", "Truyện tranh" }, // [gunskin]
	{ "Blue aura", "Hào quang xanh" }, // [gunskin]
	{ "Magic stars", "Sao phép thuật" }, // [gunskin]
	{ "Anime eyes", "Mắt anime" }, // [gunskin]
	{ "Night blossom", "Hoa anh đào đêm" }, // [gunskin]
	{ "Digital camo", "Rằn ri số" }, // [gunskin]
	{ "Desert camo", "Rằn ri sa mạc" }, // [gunskin]
	{ "Snow camo", "Rằn ri tuyết" }, // [gunskin]
	{ "Ocean camo", "Rằn ri biển" }, // [gunskin]
	{ "Brushed steel", "Thép xước" }, // [gunskin]
	{ "Carbon fiber", "Sợi carbon" }, // [gunskin]
	{ "Damascus steel", "Thép Damascus" }, // [gunskin]
	{ "Heated titanium", "Titan nung" }, // [gunskin]
	{ "Candy red", "Đỏ bóng" }, // [gunskin]
	{ "Piano black", "Đen bóng" }, // [gunskin]
	{ "Chrome", "Gương chrome" }, // [gunskin]
	{ "Hologram", "Bảy màu" }, // [gunskin]
	{ "Gold plated", "Mạ vàng" }, // [gunskin]
	{ "Silver plated", "Mạ bạc" }, // [gunskin]
	{ "Rose gold", "Mạ vàng hồng" }, // [gunskin]
	{ "Purple dream", "Tím mộng mơ" }, // [gunskin]
	{ "Purple galaxy", "Thiên hà tím" }, // [gunskin]
	{ "Diamond", "Kim cương" }, // [gunskin]
	{ "Ruby", "Hồng ngọc" }, // [gunskin]
	{ "Sapphire", "Lam ngọc" }, // [gunskin]
	{ "Emerald", "Lục bảo" }, // [gunskin]
	{ "Amethyst", "Thạch anh tím" }, // [gunskin]
	{ "Rotten flesh", "Thịt thối rữa" }, // [gunskin]
	{ "Toxic slime", "Chất nhờn độc" }, // [gunskin]
	{ "Blood splatter", "Vấy máu" }, // [gunskin]
	{ "Infected", "Nhiễm bệnh" }, // [gunskin]
	{ "Making the picture...", "Đang tạo ảnh..." }, // [gunskin]
	{ "Drag to turn the gun", "Kéo để xoay" }, // [gunskin]
	{ "own work", "tự làm" }, // [gunskin]
	{ "+ New skin", "+ Tạo skin mới" }, // [gunskin]
	{ "Equipment", "Trang bị" }, // [gunskin]
	{ "Collection", "Kho đồ" }, // [gunskin]
	{ "Design", "Thiết kế" }, // [gunskin]
	{ "Pistols", "Súng lục" }, // [gunskin]
	{ "SMG, shotguns", "Tiểu liên, shotgun" }, // [gunskin]
	{ "Rifles", "Súng trường" }, // [gunskin]
	{ "Knife in use", "Dao đang dùng" }, // [gunskin]
	{ "Gloves in use", "Tay đang dùng" }, // [gunskin]
	{ "Male", "Nam" }, // [gunskin]
	{ "+ Skin", "+ Tạo skin" }, // [gunskin]
	{ "Skins", "Skin" }, // [gunskin]
	{ "Use it", "Trang bị" }, // [gunskin]
	{ "Use this skin", "Dùng skin này" }, // [gunskin]
	{ "Edit the design", "Sửa thiết kế" }, // [gunskin]
	{ "From the side", "Xem ngang" }, // [gunskin]
	{ "In the hand", "Xem trên tay" }, // [gunskin]
	{ "No skins yet. Press \"+ New skin\" to make the first one.", "Chưa có skin nào. Bấm \"+ Tạo skin mới\" để làm cái đầu tiên." }, // [gunskin]
	{ "1. Choose a gun or a knife", "1. Chọn súng hoặc dao" }, // [gunskin]
	{ "2. Choose the model", "2. Chọn model" }, // [gunskin]
	{ "3. Start with", "3. Bắt đầu từ" }, // [gunskin]
	{ "Nothing on it", "Trống" }, // [gunskin]
	{ "Random pattern", "Mẫu ngẫu nhiên" }, // [gunskin]
	{ "+ Add", "+ Thêm" }, // [gunskin]
	{ "Built in", "Có sẵn" }, // [gunskin]
	{ "Your pictures", "Ảnh của bạn" }, // [gunskin]
	{ "Own color...", "Màu riêng..." }, // [gunskin]
	{ "Usual colors", "Về màu gốc" }, // [gunskin]
	{ "One color for the whole gun: tap a color on the left", "Một màu cho cả súng: bấm một màu bên trái" }, // [gunskin]
	{ "Put it on", "Gắn lên" }, // [gunskin]
	{ "Take a color", "Lấy màu" }, // [gunskin]
	{ "Take this color", "Dùng màu này" }, // [gunskin]
	{ "Remove the last stroke", "Xóa nét cuối" }, // [gunskin]
	{ "Remove all strokes", "Xóa hết nét vẽ" }, // [gunskin]
	{ "The skin is put on your gun when you press OK in the Inventory.", "Bấm OK trong Inventory thì súng mới đổi sang skin này." }, // [gunskin]
	{ "Submachine guns", "Tiểu liên" }, // [gunskin]
	{ "Shotguns", "Shotgun" }, // [gunskin]
	{ "Knives without a skin", "Dao chưa có skin" }, // [gunskin]
	{ "Edit", "Sửa" }, // [gunskin]
	{ "Delete this skin? It cannot be brought back.", "Xóa skin này? Xóa rồi không lấy lại được." }, // [gunskin]
	{ "This model cannot be shown", "Không xem được model này (file hỏng hoặc không phải bản CS 1.6)" }, // [gunskin]
	{ "In the list but not found:", "Có trong danh sách nhưng không tìm thấy:" }, // [gunskin]
	{ "This needs the new client library.", "Cần thư viện client mới thì mục này mới dùng được." },
	{ "No gloves in the list. The pictures are models/texture/hands/#M_S_1.bmp, #M_S_2.bmp...", "Danh sách chưa có găng nào. Ảnh đặt ở models/texture/hands/ với tên #M_S_1.bmp, #M_S_2.bmp..." },
	{ "No gloves in the list. The pictures are models/texture/hands/#F_S_1.bmp, #F_S_2.bmp...", "Danh sách chưa có găng nào. Ảnh đặt ở models/texture/hands/ với tên #F_S_1.bmp, #F_S_2.bmp..." },
	{ "Only gloves written in hands.txt in the same folder are shown, for example: 1 Red black", "Chỉ hiện găng có ghi trong hands.txt cùng thư mục, ví dụ: 1 Đỏ đen" },
	{ "Only knives written in knife.txt in the same folder are shown, for example: 1 Bayonet", "Chỉ hiện dao có ghi trong knife.txt cùng thư mục, ví dụ: 1 Bayonet" },
	{ "Buy menu", "Mua vũ khí" }, // [buyteams]
	{ "Auto buy ammo", "Mua kèm đạn" }, // [buyteams]
	{ "Other style", "Đổi kiểu" }, // [buyteams]
	{ "Rifles and snipers", "Súng trường, súng ngắm" }, // [buyteams]
	{ "SMG, shotguns, M249", "Tiểu liên, shotgun, M249" }, // [buyteams]
	{ "Current inventory", "Đồ đang mang" }, // [buyteams]
	{ "Buy time left", "Còn mua được" }, // [buyteams]
	{ "Re-buy previous", "Mua lại như trước" }, // [buyteams]
	{ "Weapon", "vũ khí" }, // [buyteams]
	{ "Go back", "Trở lại" }, // [buyteams]
	{ "Snipers", "Súng bắn tỉa" }, // [buyteams]
	{ "Exit menu", "Thoát" }, // [buyteams]
	{ "Kevlar", "Giáp" }, // [buyteams]
	{ "Kevlar + Helmet", "Giáp + mũ" }, // [buyteams]
	{ "HE Grenade", "Lựu đạn nổ" }, // [buyteams]
	{ "Flashbang", "Bom sáng" }, // [buyteams]
	{ "Smoke Grenade", "Bom khói" }, // [buyteams]
	{ "Night Vision", "Kính đêm" }, // [buyteams]
	{ "Defuse Kit", "Kìm gỡ bom" }, // [buyteams]
	{ "Tactical Shield", "Khiên" }, // [buyteams]
	{ "Quick menu", "Menu nhanh" }, // [cs16-quickmenu]
	{ "Adjust iron sight", "Chỉnh tâm ruồi" }, // [cs16-quickmenu]
	{ "Dropped guns disappear after", "Súng rơi biến mất sau" }, // [cs16-quickmenu]
	{ "Until the next round", "Tới hết vòng" }, // [cs16-quickmenu]
	{ "At once", "Ngay lập tức" }, // [cs16-quickmenu]
	{ "%d s", "%d giây" }, // [cs16-quickmenu]
	{ "Map light", "Ánh sáng map" }, // [cs16-quickmenu]
	{ "Aim assist", "Hỗ trợ ngắm" }, // [cs16-quickmenu]
	{ "Noclip", "Noclip (xuyên tường)" }, // [cs16-quickmenu]
	{ "Gun sway", "Súng lắc lư" }, // [cs16-quickmenu]
	{ "Dropped guns disappear", "Súng rơi biến mất" }, // [cs16-quickmenu]
	{ "Noclip, guns: only on your own server", "Noclip, súng rơi: chỉ có tác dụng ở server do bạn tạo" }, // [cs16-quickmenu]
	{ "Main menu", "Về menu chính" }, // [cs16-quickmenu]
	{ "Quit game now", "Thoát game ngay" }, // [cs16-quickmenu]
	{ "Back to the match", "Tiếp tục chơi" }, // [cs16-quickmenu]
	{ "Tracers and smoke", "Tia đạn và khói" }, // [cs16-quickmenu]
	{ "Bullet tracers", "Tia đạn" }, // [cs16-quickmenu]
	{ "Tracer brightness", "Độ sáng tia đạn" }, // [cs16-quickmenu]
	{ "Tracer width", "Độ dày tia đạn" }, // [cs16-quickmenu]
	{ "Tracer length", "Độ dài tia đạn" }, // [cs16-quickmenu]
	{ "Tracer color", "Màu tia đạn" }, // [cs16-quickmenu]
	{ "Muzzle smoke", "Khói đầu nòng" }, // [cs16-quickmenu]
	{ "Smoke size", "Độ lớn khói" }, // [cs16-quickmenu]
	{ "Smoke density", "Độ đậm khói" }, // [cs16-quickmenu]
	{ "Smoke duration", "Thời gian khói tan" }, // [cs16-quickmenu]
	{ "Streak", "Vệt vàng" }, // [cs16-quickmenu]
	{ "Flash", "Chớp" }, // [cs16-quickmenu]
	{ "Neon", "Neon" }, // [cs16-quickmenu]
	{ "Smoky", "Kéo khói" }, // [cs16-quickmenu]
	{ "Mine", "Của tôi" }, // [cs16-quickmenu]
	{ "My own tracers", "Tia đạn của tôi" }, // [cs16-quickmenu]
	{ "Shoot to see the change", "Bắn thử để thấy thay đổi" }, // [cs16-quickmenu]
	{ "Hold to aim (sniper)", "Giữ ngắm, thả bắn" }, // [cs16-quickmenu]
	{ "Old client library: hold to aim is missing", "File client còn cũ: chưa có giữ ngắm, thả bắn" }, // [cs16-quickmenu]
	{ "Adjust the HUD", "Chỉnh HUD" }, // [cs16-quickmenu]
	{ "Picture and textures", "Hình ảnh và texture" }, // [cs16-quickmenu]
	{ "Sharper map textures", "Làm nét texture map" }, // [cs16-quickmenu]
	{ "Picture shape", "Tỉ lệ hình" }, // [cs16-quickmenu]
	{ "Like the screen", "Gốc" }, // [cs16-quickmenu]
	{ "Faint", "Nhẹ" }, // [cs16-quickmenu]
	{ "Strong", "Đậm" }, // [cs16-quickmenu]
	{ "Stretch over the whole screen", "Kéo giãn đầy màn hình" }, // [cs16-quickmenu]
	{ "Off: black bars at the sides", "Tắt kéo giãn: viền đen hai bên" }, // [cs16-quickmenu]
	{ "Win banner", "Bảng YOU WIN" }, // [cs16-quickmenu]
	{ "Old client library: this does nothing", "File client còn cũ: chưa có tác dụng" }, // [cs16-quickmenu]
	{ "Score board", "Bảng điểm" }, // [cs16-quickmenu]
	{ "Health and armor", "Máu và giáp" }, // [cs16-quickmenu]
	{ "Ammo count", "Đạn" }, // [cs16-quickmenu]
	{ "Left - right", "Trái - phải" }, // [cs16-quickmenu]
	{ "Up - down", "Trên - dưới" }, // [cs16-quickmenu]
	{ "Shown while you are alive", "Chỉ hiện khi còn sống" }, // [cs16-quickmenu]
	{ "Shown with a gun in your hand", "Chỉ hiện khi đang cầm súng" }, // [cs16-quickmenu]
	{ "The old style cannot be moved. Choose the new style.", "Kiểu cũ không chỉnh được. Hãy chọn kiểu mới." }, // [cs16-quickmenu]
	{ "Old", "Cũ" }, // [cs16-quickmenu]
	{ "New", "Mới" }, // [cs16-quickmenu]
	{ "Dark shade", "Nền tối phía sau" }, // [cs16-quickmenu]
};

// ---------------------------------------------------------------------------
// [cs16-zh] Simplified Chinese
// ---------------------------------------------------------------------------
static const pcLangPair_t s_pcLangZh[] =
{
	{ "* Uses Opus Codec.\nOpen, royalty-free, highly versatile audio codec.", "* 使用 Opus 编码。\n开源、免版税、用途广泛的音频编码。" },
	{ "Activate", "激活" },
	{ "Add server", "添加服务器" },
	{ "Add, remove, edit touch buttons", "添加、删除、编辑触屏按钮" },
	{ "Additive", "叠加" },
	{ "Adv. Controls", "高级控制" },
	{ "Adv. Options", "高级选项" },
	{ "Allow download", "允许下载" },
	{ "Allow download of files from servers", "允许从服务器下载文件" },
	{ "Alpha:", "透明度：" },
	{ "Apply selected profile", "应用所选配置" },
	{ "Auto scale HUD", "自动缩放 HUD" },
	{ "Axis binding map", "摇杆轴绑定" },
	{ "Blue:", "蓝：" },
	{ "Borderless", "无边框" },
	{ "Built-in device gyroscope options", "设备陀螺仪选项" },
	{ "Built-in touch actions", "内置触屏操作" },
	{ "Builtin on-screen keyboard", "内置屏幕键盘" },
	{ "Cancel file selection", "取消选择文件" },
	{ "Cap your game frame rate", "限制游戏帧率" },
	{ "Causes the screen to 'spring' back to looking straight ahead when you move forward", "向前移动时视角自动回正" },
	{ "Change gamepad axis and button settings", "更改手柄摇杆和按键设置" },
	{ "Change keyboard and mouse settings", "更改键盘和鼠标设置" },
	{ "Change screen size, video mode and gamma", "更改屏幕尺寸、显示模式和伽马" },
	{ "Change sound volume and quality", "更改音量和音质" },
	{ "Change touch settings and buttons", "更改触屏设置和按钮" },
	{ "Changing level on server", "服务器正在更换地图" },
	{ "Check for updates", "检查更新" },
	{ "Check the Internet for updates?", "联网检查更新？" },
	{ "Choose logo color", "选择标志颜色" },
	{ "Choose your player name, and select visual options for your character", "设置玩家名称和角色外观" },
	{ "Colors", "颜色" },
	{ "Command", "命令" },
	{ "Command rate (cl_cmdrate)", "命令频率 (cl_cmdrate)" },
	{ "Command:", "命令：" },
	{ "Connection problem", "连接问题" },
	{ "Controls", "控制" },
	{ "Crosshair", "准星" },
	{ "DSL or PPTP with limited packet size", "DSL 或 PPTP（数据包大小受限）" },
	{ "Deadzones", "死区" },
	{ "Delete", "删除" },
	{ "Delete saved game", "删除存档" },
	{ "Delete selected button", "删除所选按钮" },
	{ "Delete selected button?", "删除所选按钮？" },
	{ "Delete selected profile?", "删除所选配置？" },
	{ "Delete this saved game?", "删除此存档？" },
	{ "Detail textures", "细节纹理" },
	{ "Direct", "直连" },
	{ "Direction:", "方向：" },
	{ "Disable DSP effects", "关闭 DSP 音效" },
	{ "Disconnect from server", "断开服务器连接" },
	{ "Done", "完成" },
	{ "Downloading %s \nfrom %s", "正在下载 %s \n来自 %s" },
	{ "During play, you can quickly save your game by pressing %s.\nLoad this game again by pressing %s.", "游戏中按 %s 可快速存档。\n按 %s 可再次读取此存档。" },
	{ "Editor", "编辑器" },
	{ "Enable Built-in Gyroscope", "启用设备陀螺仪" },
	{ "Enable Gamepad Gyroscope", "启用手柄陀螺仪" },
	{ "Enable acceleration", "启用加速" },
	{ "Enable builtin on-screen keyboard in case your platform doesn't have any", "设备没有键盘时启用内置屏幕键盘" },
	{ "Enable developer console", "启用开发者控制台" },
	{ "Enable or disable grid", "开启 / 关闭网格" },
	{ "Enable or disable touch controls", "开启 / 关闭触屏控制" },
	{ "Enable the weapon aiming crosshair", "显示武器准星" },
	{ "Enable touch", "启用触屏" },
	{ "Enable using game controller in game", "在游戏中使用手柄" },
	{ "Enable vibration", "启用振动" },
	{ "Enter server Internet address\n(e.g., 209.255.10.255:27015)", "输入服务器地址\n（例如 209.255.10.255:27015）" },
	{ "Evdev input (root)", "Evdev 输入 (root)" },
	{ "Exponent", "指数" },
	{ "Exponent factor, more aggressive (touch_exp_mult)", "指数系数，更灵敏 (touch_exp_mult)" },
	{ "FPS limit", "帧率上限" },
	{ "Favorite", "收藏" },
	{ "Female", "女" },
	{ "Press again to select", "再按一次选择该角色" },
	{ "Favorites", "收藏" },
	{ "Forward", "前进" },
	{ "Forward movement sensitivity", "前进灵敏度" },
	{ "Fullscreen", "全屏" },
	{ "Game options", "游戏选项" },
	{ "Go back to the Main menu", "返回主菜单" },
	{ "Go back to the previous menu", "返回上一菜单" },
	{ "Green:", "绿：" },
	{ "Grid", "网格" },
	{ "Gyro pitch deadzone", "陀螺仪俯仰死区" },
	{ "Gyro roll deadzone", "陀螺仪横滚死区" },
	{ "Gyro yaw deadzone", "陀螺仪偏航死区" },
	{ "Gyroscope", "陀螺仪" },
	{ "Hide", "隐藏" },
	{ "History", "历史" },
	{ "Horizontal", "水平" },
	{ "Horizontal gyro sensitivity", "陀螺仪水平灵敏度" },
	{ "Horizontal look sensitivity", "水平视角灵敏度" },
	{ "Horizontal wheel", "水平滚轮" },
	{ "How many commands sent to server per second", "每秒发送到服务器的命令数" },
	{ "How many updates sent from server per second", "服务器每秒发送的更新数" },
	{ "IP", "IP" },
	{ "If you do not have touchscreen, or joystick, you will not be able to play without mouse.\nAre you sure to disable mouse?", "如果没有触屏或手柄，关闭鼠标后将无法游戏。\n确定要关闭鼠标吗？" },
	{ "Ignore mouse", "忽略鼠标" },
	{ "Ignore mouse input", "不接收鼠标输入" },
	{ "In combination with your mouse look modifier, causes left-right movements to strafe instead of turn", "配合鼠标视角键时，左右移动鼠标变为平移而不是转向" },
	{ "Increase look precision", "提高视角精度" },
	{ "Input devices", "输入设备" },
	{ "Internet game", "互联网游戏" },
	{ "Invalid address", "地址无效" },
	{ "Invalid maxplayers value entered.\nPlease enter a value from 2 to %d.", "最大玩家数无效。\n请输入 2 到 %d 之间的数值。" },
	{ "Invalid protocol", "协议无效" },
	{ "Invert", "反转" },
	{ "Invert forward movement axis", "反转前进轴" },
	{ "Invert horizontal gyro axis", "反转陀螺仪水平轴" },
	{ "Invert pitch axis", "反转俯仰轴" },
	{ "Invert roll gyro axis", "反转陀螺仪横滚轴" },
	{ "Invert side movement axis", "反转平移轴" },
	{ "Invert vertical gyro axis", "反转陀螺仪垂直轴" },
	{ "Invert yaw axis", "反转偏航轴" },
	{ "Join a network game will exit any current game, OK to exit?", "加入网络游戏将退出当前游戏，确定吗？" },
	{ "Join game", "加入游戏" },
	{ "Keep this resolution? %i seconds remaining", "保留此分辨率？剩余 %i 秒" },
	{ "Kills", "击杀" },
	{ "LAN game", "局域网游戏" },
	{ "Limit traffic (bytes per second)", "限制流量（字节/秒）" },
	{ "Lock", "锁定" },
	{ "Lock button editing", "锁定按钮编辑" },
	{ "Logo Color", "标志颜色" },
	{ "Look (touchpad)", "视角（触摸板）" },
	{ "Look X", "视角 X" },
	{ "Look Y", "视角 Y" },
	{ "Look precision", "视角精度" },
	{ "Look spring", "视角回正" },
	{ "Look strafe", "视角平移" },
	{ "MP", "多人" },
	{ "Move (D-Pad)", "移动（方向键）" },
	{ "Move (centered joystick)", "移动（居中摇杆）" },
	{ "Move (joystick)", "移动（摇杆）" },
	{ "Mute when inactive", "切到后台时静音" },
	{ "Name", "名称" },
	{ "Need for some servers. Will disable mouse in menu too", "部分服务器需要。菜单中也会禁用鼠标" },
	{ "Network speed (rate)", "网络速度 (rate)" },
	{ "New Button:", "新按钮：" },
	{ "New Profile:", "新配置：" },
	{ "No logo", "无标志" },
	{ "No preview", "无预览" },
	{ "Nonlinear looking (touch_nonlinear_look)", "非线性视角 (touch_nonlinear_look)" },
	{ "Normal internet connection", "普通网络连接" },
	{ "Not supported on your GPU", "你的 GPU 不支持" },
	{ "On-screen controls for touchscreen", "触屏上的操作按钮" },
	{ "Open interactive editor", "打开可视化编辑器" },
	{ "Overbrights", "高光增强" },
	{ "Pick", "选择" },
	{ "Pick command", "选择命令" },
	{ "Pick command from key bindings list", "从按键列表中选择命令" },
	{ "Ping", "延迟" },
	{ "Pitch", "俯仰" },
	{ "Play the demo chapter on selected difficulty", "以所选难度游玩演示章节" },
	{ "Player Name", "玩家名称" },
	{ "Players", "玩家" },
	{ "Please, choose another player name", "请换一个玩家名称" },
	{ "Power acceleration factor (touch_pow_factor)", "幂加速系数 (touch_pow_factor)" },
	{ "Power factor", "幂系数" },
	{ "Power multiplier", "幂倍数" },
	{ "Pre-multiplier for pow (touch_pow_mult)", "幂前置倍数 (touch_pow_mult)" },
	{ "Preset:", "预设：" },
	{ "Presets:", "预设：" },
	{ "Press a key or button", "请按一个键或按钮" },
	{ "Press this to enable full mouse and keyboard control on Android", "在安卓上启用完整的键鼠控制" },
	{ "Previews", "预览" },
	{ "Profiles:", "配置：" },
	{ "Really disconnect?", "确定断开连接？" },
	{ "Red:", "红：" },
	{ "Refresh", "刷新" },
	{ "Reset", "重置" },
	{ "Reset all buttons?", "重置所有按钮？" },
	{ "Reset sensitivity options?", "重置灵敏度设置？" },
	{ "Reset touch to default state", "将触屏恢复默认" },
	{ "Restart the game to apply changes", "重启游戏后生效" },
	{ "Roll", "横滚" },
	{ "SP", "单人" },
	{ "Save as new button", "另存为新按钮" },
	{ "Save changed and go back to the Customize Menu", "保存并返回自定义菜单" },
	{ "Save new profile", "保存新配置" },
	{ "Save\\Load Game", "保存 / 读取游戏" },
	{ "Screen size", "屏幕尺寸" },
	{ "Select", "选择" },
	{ "Select network mode:", "选择网络模式：" },
	{ "Select texture from list", "从列表中选择纹理" },
	{ "Sensitivity", "灵敏度" },
	{ "Server 'ping' time:", "服务器延迟：" },
	{ "Server IP address:", "服务器 IP 地址：" },
	{ "Server Options", "服务器选项" },
	{ "Server Rule", "服务器规则" },
	{ "Server already in favorites", "服务器已在收藏中" },
	{ "Server hostname:", "服务器名称：" },
	{ "Set axis binding", "设置摇杆轴" },
	{ "Set button additive draw mode", "按钮使用叠加绘制" },
	{ "Set grid size", "网格大小" },
	{ "Set up the game on the local area network", "在局域网中创建游戏" },
	{ "Set video modes and configure 3D accelerators.", "设置显示模式和 3D 加速。" },
	{ "Set video options such as screen size, gamma and image quality.", "设置屏幕尺寸、伽马和画质。" },
	{ "Show 3D preview", "显示 3D 预览" },
	{ "Show button only in multiplayer", "仅在多人游戏中显示按钮" },
	{ "Show button only in singleplayer", "仅在单人游戏中显示按钮" },
	{ "Show console", "显示控制台" },
	{ "Show/hide button", "显示 / 隐藏按钮" },
	{ "Side", "平移" },
	{ "Side movement sensitivity", "平移灵敏度" },
	{ "Sideways tilt gyro sensitivity", "陀螺仪侧倾灵敏度" },
	{ "Size", "大小" },
	{ "Skip", "跳过" },
	{ "Slow connection mode (64kbps)", "慢速网络 (64kbps)" },
	{ "Spectate game", "观战" },
	{ "Spectate internet games", "观看互联网游戏" },
	{ "Starting a new game will exit any current game, OK to exit?", "开始新游戏将退出当前游戏，确定吗？" },
	{ "Stripes:", "条纹：" },
	{ "Texture alpha channel", "纹理透明通道" },
	{ "Texture blue channel", "纹理蓝色通道" },
	{ "Texture filtering", "纹理过滤" },
	{ "Texture green channel", "纹理绿色通道" },
	{ "Texture red channel", "纹理红色通道" },
	{ "Texture:", "纹理：" },
	{ "Time", "时间" },
	{ "Title", "标题" },
	{ "Toggle mouse, touch controls", "切换鼠标 / 触屏控制" },
	{ "Too many lost packets while connecting!\nPlease select network settings", "连接时丢包过多！\n请选择网络设置" },
	{ "Touch", "触屏" },
	{ "Touch buttons", "触屏按钮" },
	{ "Touch options", "触屏选项" },
	{ "Touch sensitivity and profile options", "触屏灵敏度和配置" },
	{ "Turns on console when engine was run without -console or -dev parameter", "未使用 -console 或 -dev 参数启动时也开启控制台" },
	{ "Unfavorite", "取消收藏" },
	{ "Update", "更新" },
	{ "Update rate (cl_updaterate)", "更新频率 (cl_updaterate)" },
	{ "Use Alpha DSP effects", "使用 Alpha DSP 音效" },
	{ "Use NAT Bypass instead of direct mode", "使用 NAT 穿透代替直连" },
	{ "Use VBO", "使用 VBO" },
	{ "Use device motion sensors for aiming", "使用设备体感瞄准" },
	{ "Use gamepad motion sensors for aiming", "使用手柄体感瞄准" },
	{ "Use selected file", "使用所选文件" },
	{ "Value", "数值" },
	{ "Ver", "版本" },
	{ "Vertical", "垂直" },
	{ "Vertical gyro sensitivity", "陀螺仪垂直灵敏度" },
	{ "Vertical look sensitivity", "垂直视角灵敏度" },
	{ "Vertical wheel", "垂直滚轮" },
	{ "Vibration", "振动" },
	{ "Video modes", "显示模式" },
	{ "Video options", "视频选项" },
	{ "View game info", "查看游戏信息" },
	{ "View list of a game internet servers and join the one of your choice", "查看互联网服务器列表并加入你选择的服务器" },
	{ "Visit web site", "访问网站" },
	{ "WON background is not available", "WON 背景不可用" },
	{ "Water ripples", "水面波纹" },
	{ "Window mode", "窗口模式" },
	{ "Windowed", "窗口化" },
	{ "Yaw", "偏航" },
	{ "^1WARNING: This is an experimental option and turning it on might break mods!^7\n\nReload the game or reconnect to the server to apply the settings.", "^1警告：这是实验性选项，开启后可能导致模组出错！^7\n\n重新载入游戏或重新连接服务器后生效。" },
	{ "any", "任意" },
	{ "any map", "任意地图" },
	{ "empty", "空" },
	{ "full", "满" },
	{ "not empty", "非空" },
	{ "not full", "未满" },
	{ "ping", "延迟" },
	{ "GameUI_Action", "动作" },
	{ "GameUI_Alternate", "备用键" },
	{ "GameUI_Apply", "应用" },
	{ "GameUI_Audio", "音频" },
	{ "GameUI_Auto", "自动" },
	{ "GameUI_AutoAim", "自动瞄准" },
	{ "GameUI_AutoaimLabel", "自动瞄准" },
	{ "GameUI_Brightness", "亮度" },
	{ "GameUI_Cancel", "取消" },
	{ "GameUI_ChangeGame", "更换游戏" },
	{ "GameUI_Console", "控制台" },
	{ "GameUI_Disconnected", "已断开连接" },
	{ "GameUI_Easy", "简单" },
	{ "GameUI_EnableVoice", "启用语音" },
	{ "GameUI_EstablishingConnection", "正在建立连接" },
	{ "GameUI_ForceGameRestart", "需要重启游戏才能生效" },
	{ "GameUI_Game", "游戏" },
	{ "GameUI_GameMenu_ChangeGame", "更换游戏" },
	{ "GameUI_GameMenu_CreateServer", "创建服务器" },
	{ "GameUI_GameMenu_Customize", "自定义" },
	{ "GameUI_GameMenu_Disconnect", "断开连接" },
	{ "GameUI_GameMenu_FindServers", "查找服务器" },
	{ "GameUI_GameMenu_LoadGame", "读取游戏" },
	{ "GameUI_GameMenu_NewGame", "新游戏" },
	{ "GameUI_GameMenu_Options", "选项" },
	{ "GameUI_GameMenu_PlayerList", "玩家列表" },
	{ "GameUI_GameMenu_Quit", "退出" },
	{ "GameUI_GameMenu_ResumeGame", "继续游戏" },
	{ "GameUI_GameMenu_SaveGame", "保存游戏" },
	{ "GameUI_Gamma", "伽马" },
	{ "GameUI_HEVSuitVolume", "HEV 防护服音量" },
	{ "GameUI_Hard", "困难" },
	{ "GameUI_HighModels", "高质量模型" },
	{ "GameUI_Joystick", "手柄" },
	{ "GameUI_JoystickLabel", "使用手柄" },
	{ "GameUI_KeyButton", "按键" },
	{ "GameUI_KeyboardSettingsText", "将所有按键恢复默认？" },
	{ "GameUI_Large", "大" },
	{ "GameUI_Load", "读取" },
	{ "GameUI_LoadGame", "读取游戏" },
	{ "GameUI_LoadGameHelp", "读取一个存档" },
	{ "GameUI_Loading", "加载中..." },
	{ "GameUI_MP3Volume", "音乐音量" },
	{ "GameUI_Map", "地图" },
	{ "GameUI_MaxPlayers", "最大玩家数" },
	{ "GameUI_Medium", "中" },
	{ "GameUI_MouseFilter", "鼠标平滑" },
	{ "GameUI_MouseFilterLabel", "鼠标平滑" },
	{ "GameUI_MouseLook", "鼠标视角" },
	{ "GameUI_MouseLookLabel", "鼠标视角" },
	{ "GameUI_MouseSensitivity", "鼠标灵敏度" },
	{ "GameUI_Multiplayer", "多人游戏" },
	{ "GameUI_MultiplayerAdvanced", "高级" },
	{ "GameUI_NewGame", "新游戏" },
	{ "GameUI_OK", "确定" },
	{ "GameUI_Options", "选项" },
	{ "GameUI_ParseServerInfo", "正在读取服务器信息" },
	{ "GameUI_Password", "密码" },
	{ "GameUI_PasswordPrompt", "该服务器需要密码" },
	{ "GameUI_PlayGame_Alt", "开始游戏" },
	{ "GameUI_PlayerName", "玩家名称" },
	{ "GameUI_PrecachingResources", "正在加载资源" },
	{ "GameUI_Quit", "退出" },
	{ "GameUI_QuitConfirmationText", "确定要退出游戏吗？" },
	{ "GameUI_QuitConfirmationTitle", "退出游戏" },
	{ "GameUI_RandomMap", "< 随机地图 >" },
	{ "GameUI_RawInput", "原始输入" },
	{ "GameUI_RawInputLabel", "原始输入" },
	{ "GameUI_Renderer", "渲染器" },
	{ "GameUI_Resolution", "分辨率" },
	{ "GameUI_ReverseMouse", "反转鼠标" },
	{ "GameUI_ReverseMouseLabel", "反转鼠标" },
	{ "GameUI_Save", "保存" },
	{ "GameUI_SaveGame", "保存游戏" },
	{ "GameUI_SaveGameHelp", "保存当前游戏" },
	{ "GameUI_SaveGame_Current", "当前" },
	{ "GameUI_SaveGame_New", "新建" },
	{ "GameUI_SaveGame_NewSavedGame", "新存档" },
	{ "GameUI_ServerName", "服务器名称" },
	{ "GameUI_Small", "小" },
	{ "GameUI_SoundEffectVolume", "音效音量" },
	{ "GameUI_SpraypaintImage", "喷漆图案" },
	{ "GameUI_StartingServer", "正在启动服务器" },
	{ "GameUI_Time", "时间" },
	{ "GameUI_TrainingRoom", "训练室" },
	{ "GameUI_Translucent", "半透明" },
	{ "GameUI_Type", "类型" },
	{ "GameUI_UseDefaults", "恢复默认" },
	{ "GameUI_VSync", "垂直同步" },
	{ "GameUI_Video", "视频" },
	{ "GameUI_VoiceReceiveVolume", "接收语音音量" },
	{ "GameUI_VoiceTransmitVolume", "发送语音音量" },
	{ "Cstrike_Join_Team", "选择阵营" },
	{ "Cstrike_Join_Class", "选择角色" },
	{ "Cstrike_Terrorist_Forces", "恐怖分子" },
	{ "Cstrike_CT_Forces", "反恐精英" },
	{ "Cstrike_VIP_Team", "VIP" },
	{ "Cstrike_Team_AutoAssign", "自动分配" },
	{ "Cstrike_Auto_Select", "自动选择" },
	{ "Cstrike_Menu_Spectate", "观战" },
	{ "Cstrike_Cancel", "取消" },
	{ "Cstrike_Buy_Menu", "购买菜单" },
	{ "Cstrike_Select_Category", "选择类别" },
	{ "Cstrike_Pistols", "手枪" },
	{ "Cstrike_Shotguns", "霰弹枪" },
	{ "Cstrike_SubMachineGuns", "冲锋枪" },
	{ "Cstrike_Rifles", "步枪" },
	{ "Cstrike_MachineGuns", "机枪" },
	{ "Cstrike_Prim_Ammo", "主武器弹药" },
	{ "Cstrike_Sec_Ammo", "副武器弹药" },
	{ "Cstrike_Equipment", "装备" },
	{ "Cstrike_BuyMenuAutobuy", "自动购买" },
	{ "Cstrike_BuyMenuRebuy", "重复购买" },
	{ "< Random Map >", "< 随机地图 >" },
	{ "1 bot", "1 个机器人" },
	{ "2 bots", "2 个机器人" },
	{ "4 bots", "4 个机器人" },
	{ "6 bots", "6 个机器人" },
	{ "8 bots", "8 个机器人" },
	{ "10 bots", "10 个机器人" },
	{ "12 bots", "12 个机器人" },
	{ "16 bots", "16 个机器人" },
	{ "20 bots", "20 个机器人" },
	{ "24 bots", "24 个机器人" },
	{ "31 bots", "31 个机器人" },
	{ "1 min", "1 分钟" },
	{ "10 min", "10 分钟" },
	{ "15 min", "15 分钟" },
	{ "20 min", "20 分钟" },
	{ "25 min", "25 分钟" },
	{ "30 min", "30 分钟" },
	{ "45 min", "45 分钟" },
	{ "60 min", "60 分钟" },
	{ "3 sec", "3 秒" },
	{ "6 sec", "6 秒" },
	{ "10 sec", "10 秒" },
	{ "15 sec", "15 秒" },
	{ "25 sec", "25 秒" },
	{ "30 sec", "30 秒" },
	{ "35 sec", "35 秒" },
	{ "45 sec", "45 秒" },
	{ "60 sec", "60 秒" },
	{ "90 sec", "90 秒" },
	{ "Action", "动作" },
	{ "Advanced Options", "高级选项" },
	{ "Advanced Settings", "高级设置" },
	{ "Advanced...", "高级..." },
	{ "Allow downloads", "允许下载" },
	{ "Allow flashlight", "允许手电筒" },
	{ "Allow grenades", "允许手雷" },
	{ "Allow machine guns", "允许机枪" },
	{ "Allow shotguns", "允许霰弹枪" },
	{ "Allow sniper rifles", "允许狙击枪" },
	{ "Allow spectators", "允许观战" },
	{ "Alternate", "备用键" },
	{ "Any team", "任意阵营" },
	{ "Apply", "应用" },
	{ "Are you sure you want to quit?", "确定要退出吗？" },
	{ "Audio", "音频" },
	{ "Auto size", "自动" },
	{ "Auto team balance", "自动平衡阵营" },
	{ "Auto-aim", "自动瞄准" },
	{ "Auto-help", "自动提示" },
	{ "Auto-switch to new weapon", "自动切换到新拾取的武器" },
	{ "Avoid screen notch", "避开屏幕刘海" },
	{ "Blue", "蓝" },
	{ "Bots", "机器人" },
	{ "Bots join", "机器人加入" },
	{ "Bots let humans do objectives", "机器人让玩家完成目标" },
	{ "Brightness", "亮度" },
	{ "Brown", "棕" },
	{ "Buy time", "购买时间" },
	{ "C4 timer", "C4 计时" },
	{ "Cancel", "取消" },
	{ "Center player names", "玩家名称居中" },
	{ "Change Game", "更换游戏" },
	{ "Clear key", "清除按键" },
	{ "Color: only for 8-bit BMP sprays", "颜色：仅适用于 8 位 BMP 喷漆" },
	{ "Console", "控制台" },
	{ "Counter-Terrorists", "反恐精英" },
	{ "Create Server", "创建服务器" },
	{ "Crosshair appearance", "准星样式" },
	{ "Crosshair...", "准星..." },
	{ "Customize", "自定义" },
	{ "Dark gray", "深灰" },
	{ "Default", "默认" },
	{ "Difficulty", "难度" },
	{ "Disconnect", "断开连接" },
	{ "Easy", "简单" },
	{ "Edit key", "编辑按键" },
	{ "Edit layout...", "编辑布局..." },
	{ "Enable voice in this mod", "在此模组中启用语音" },
	{ "Expert", "专家" },
	{ "Fill", "填满" },
	{ "Find Servers", "查找服务器" },
	{ "Footsteps", "脚步声" },
	{ "Forward zone", "前进区域" },
	{ "Freeze time", "冻结时间" },
	{ "Friendly fire off", "关闭友军伤害" },
	{ "Game", "游戏" },
	{ "Game Options", "游戏选项" },
	{ "Gamepad", "手柄" },
	{ "Gamma", "伽马" },
	{ "Green", "绿" },
	{ "HEV suit volume", "HEV 防护服音量" },
	{ "Hard", "困难" },
	{ "High quality models", "高质量模型" },
	{ "Input devices...", "输入设备..." },
	{ "Joystick...", "手柄..." },
	{ "Key", "按键" },
	{ "Keyboard", "键盘" },
	{ "LAN Servers", "局域网服务器" },
	{ "LAN game only", "仅限局域网" },
	{ "Large", "大" },
	{ "Left-handed weapons", "左手持枪" },
	{ "Light blue", "浅蓝" },
	{ "Light gray", "浅灰" },
	{ "Load Game", "读取游戏" },
	{ "Loading...", "加载中..." },
	{ "Look acceleration", "视角加速" },
	{ "Map", "地图" },
	{ "Match", "按玩家数" },
	{ "Max. players", "最大玩家数" },
	{ "Max. rounds", "最大回合数" },
	{ "Medium", "中" },
	{ "Minimal", "最低" },
	{ "More options...", "更多选项..." },
	{ "More...", "更多..." },
	{ "Mouse", "鼠标" },
	{ "Mouse filter", "鼠标平滑" },
	{ "Mouse sensitivity", "鼠标灵敏度" },
	{ "Multiplayer", "多人游戏" },
	{ "Music volume", "音乐音量" },
	{ "New Game", "新游戏" },
	{ "No bots", "无机器人" },
	{ "No limit", "无限制" },
	{ "No maps found (maps.lst).", "未找到地图 (maps.lst)。" },
	{ "No player models found", "未找到角色模型" },
	{ "No sprays found in logos/", "logos/ 中没有喷漆图案" },
	{ "None", "无" },
	{ "Normal", "普通" },
	{ "Number of bots", "机器人数量" },
	{ "Off", "关" },
	{ "Options", "选项" },
	{ "Orange", "橙" },
	{ "Password", "密码" },
	{ "Player List", "玩家列表" },
	{ "Player Setup", "角色设置" },
	{ "Player model", "角色模型" },
	{ "Player name", "玩家名称" },
	{ "Press a key or button (ESC = cancel)", "请按一个键或按钮（ESC = 取消）" },
	{ "Profiles...", "配置..." },
	{ "Punish team killers", "惩罚误杀队友者" },
	{ "Quit", "退出" },
	{ "Quit Game", "退出游戏" },
	{ "Quota mode", "机器人数量模式" },
	{ "Radio chatter", "无线电对话" },
	{ "Radio only", "仅无线电" },
	{ "Raw input", "原始输入" },
	{ "Red", "红" },
	{ "Renderer (restart to apply)", "渲染器（重启后生效）" },
	{ "Restore the default key bindings?", "恢复默认按键设置？" },
	{ "Resume Game", "继续游戏" },
	{ "Reverse mouse", "反转鼠标" },
	{ "Round time", "回合时间" },
	{ "Rules for the next game. The server reads them when the map starts.", "下一局的规则。服务器在地图开始时读取。" },
	{ "Save / Load", "保存 / 读取" },
	{ "Save Game", "保存游戏" },
	{ "Server", "服务器" },
	{ "Server name", "服务器名称" },
	{ "Servers", "服务器" },
	{ "Settings of the built-in bots (bot_* cvars).", "内置机器人设置（bot_* 变量）。" },
	{ "Show FPS", "显示帧率" },
	{ "Show crosshair", "显示准星" },
	{ "Show grid in editor", "编辑时显示网格" },
	{ "Side zone", "平移区域" },
	{ "Small", "小" },
	{ "Sound effect volume", "音效音量" },
	{ "Spray paint image", "喷漆图案" },
	{ "Start", "开始" },
	{ "Start money", "初始金钱" },
	{ "Starting a new game will exit the current game.", "开始新游戏将退出当前游戏。" },
	{ "Terrorists", "恐怖分子" },
	{ "The spray is saved when you press OK or Apply. In Counter-Strike the server picks the player model from your team and class.", "按确定或应用后保存喷漆。在反恐精英中，服务器会根据你的阵营和角色选择模型。" },
	{ "Time limit", "时间限制" },
	{ "Touch Buttons", "触屏按钮" },
	{ "Touch Options", "触屏选项" },
	{ "Touch buttons...", "触屏按钮..." },
	{ "Translucent", "半透明" },
	{ "Uses the Opus codec: open, royalty-free, highly versatile audio codec.", "使用 Opus 编码：开源、免版税、用途广泛的音频编码。" },
	{ "Use defaults", "恢复默认" },
	{ "Vertical sync", "垂直同步" },
	{ "Video", "视频" },
	{ "Video Modes", "显示模式" },
	{ "Video Options", "视频选项" },
	{ "Voice", "语音" },
	{ "Voice receive volume", "接收语音音量" },
	{ "Voice transmit volume", "发送语音音量" },
	{ "White", "白" },
	{ "Language", "语言" },
	{ "Main menu size", "主菜单大小" },
	{ "Window size", "窗口大小" },
	{ "Downloading from the server:", "正在从服务器下载：" },
	{ "Receiving data from the server", "正在接收服务器数据" },
	{ "Waiting for the server", "正在等待服务器" },
	{ "Yellow", "黄" },
	{ "Language (restart the game to apply)", "语言（重启游戏后生效）" },
	{ "Player", "玩家" },
	{ "Auto-join this team and character when the game starts", "游戏开始时自动加入此阵营和角色" },
	{ "Your team and character when the game starts.", "游戏开始时你的阵营和角色。" },
	{ "Team", "阵营" },
	{ "Auto-select", "自动选择" },
	{ "Terrorist", "恐怖分子" },
	{ "Counter-Terrorist", "反恐精英" },
	{ "Spectator", "观战者" },
	{ "Character", "角色" },
	{ "Character (not used by spectators)", "角色（观战者不需要）" },
	{ "Character (auto team: the same place in the list of CT)", "角色（自动阵营：进入 CT 时使用列表中相同位置的角色）" },
	{ "Random", "随机" },
	{ "Select this character", "选择该角色" },
	{ "Join this team", "加入此阵营" },
	{ "Members", "成员" },
	{ "Buy", "购买" },
	{ "Choose a category", "请在左侧选择武器类别" },
	{ "Damage", "伤害" },
	{ "Fire rate", "射速" },
	{ "Accuracy", "精准度" },
	{ "Mobility", "机动性" },
	{ "Chinese", "简体中文" },
	{ "Game mode", "游戏模式" },
	{ "Mode", "模式" },
	{ "Frag limit", "击杀上限" },
	{ "Respawn delay", "复活延迟" },
	{ "Spawn protection", "复活保护" },
	{ "Weapons", "武器" },
	{ "Play as", "对战方式" },
	{ "Run speed", "移动速度" },
	{ "Random spawn", "随机出生点" },
	{ "Gun changes", "换枪" },
	{ "Bot type", "机器人类型" },
	{ "Classic", "经典" },
	{ "Team Deathmatch", "团队死斗" },
	{ "Deathmatch", "个人死斗" },
	{ "Gun Random", "随机枪械" },
	{ "Knife", "刀战" },
	{ "1 sec", "1 秒" },
	{ "2 sec", "2 秒" },
	{ "5 sec", "5 秒" },
	{ "Free", "免费" },
	{ "Paid ($)", "付费 ($)" },
	{ "Teams (T vs CT)", "团队 (T 对 CT)" },
	{ "Free for all", "个人混战" },
	{ "Fast", "快" },
	{ "Very fast", "很快" },
	{ "On", "开" },
	{ "Every spawn", "每次复活" },
	{ "Every kill", "每次击杀" },
	{ "ZBot (CS bot)", "ZBot (CS 机器人)" },
	{ "YaPB", "YaPB" },
	{ "Original rules: bomb / hostage rounds.", "原版规则：爆破 / 解救人质回合。" },
	{ "Round time, money... are in the Game tab.", "回合时间、金钱等在“游戏”页设置。" },
	{ "Free: always $16000, buy anywhere.", "免费：始终 $16000，随地都可购买。" },
	{ "Plugin mode (AMX Mod X), played on the classic rules.", "AMX Mod X 模式，使用原版规则。" },
	{ "No plugins-mode.ini file: this mode will not load.", "没有 plugins-mode.ini 文件：不会使用此模式。" },
	{ "Customize crosshair", "自定义准星" },
	{ "Customize crosshair...", "自定义准星..." },
	{ "Shape", "形状" },
	{ "Color", "颜色" },
	{ "Movement", "移动" },
	{ "Classic CS 1.6 crosshair", "CS 1.6 经典准星" },
	{ "Custom crosshair", "自定义准星" },
	{ "Cross", "十字" },
	{ "T shape", "T 形" },
	{ "X shape", "X 形" },
	{ "No lines", "无线条" },
	{ "Dark wall", "暗墙" },
	{ "Sand wall", "沙色墙" },
	{ "Bright wall", "亮墙" },
	{ "Night", "夜晚" },
	{ "Lines", "线条" },
	{ "Center dot", "中心点" },
	{ "Line length", "线条长度" },
	{ "Gap", "间隙" },
	{ "Thickness", "粗细" },
	{ "Black outline", "黑色描边" },
	{ "Circle radius", "圆圈半径" },
	{ "Dot size", "点大小" },
	{ "Circle, X shape and dot size need the new client library.", "圆圈、X 形和点大小需要新的客户端库。" },
	{ "Quick colors", "快速颜色" },
	{ "Opacity", "不透明度" },
	{ "Glow (add to the background)", "发光 (与背景叠加)" },
	{ "Spread while shooting (0 = never moves)", "射击时扩散 (0 = 不动)" },
	{ "Also spread when running and jumping", "跑步和跳跃时也扩散" },
	{ "Each weapon has its own gap", "每种武器有自己的间隙" },
	{ "The preview shows the crosshair while standing still.", "预览显示的是站立不动时的准星。" },
	{ "Spread when moving and shooting", "移动和射击时扩散" },
	{ "Tap a style below to switch to the custom crosshair.", "点按下方的样式即可切换到自定义准星。" },
	{ "Background", "背景" },
	{ "Ready-made styles", "现成样式" },
	{ "Defaults", "默认" },
	{ "Customize touch buttons", "自定义触摸按钮" },
	{ "Choose a touch layout", "选择触摸布局" },
	{ "Choose a touch layout...", "选择触摸布局..." },
	{ "Ready-made", "现成" },
	{ "My profiles", "我的配置" },
	{ "Default profile", "默认配置" },
	{ "Phone (ahsim)", "手机 (ahsim)" },
	{ "Phone (poverony)", "手机 (poverony)" },
	{ "PS Vita (hardware buttons)", "PS Vita (实体按键)" },
	{ "Phone (swank)", "手机 (swank)" },
	{ "Tablet (poverony)", "平板 (poverony)" },
	{ "The new touch layout is in use.", "新的触摸布局已启用。" },
	{ "Edit...", "编辑..." },
	{ "Type a name for the profile first.", "请先输入配置名称。" },
	{ "This profile exists already. Replace it?", "该配置已存在。要替换吗？" },
	{ "Tap to go back", "点按返回" },
	{ "In use", "使用中" },
	{ "No layouts were found.", "没有找到布局。" },
	{ "Keep my skill buttons (kick, slide, iron sight...)", "保留我的技能按钮 (踢、滑铲、瞄准...)" },
	{ "Keep my look speed", "保留我的视角速度" },
	{ "Save the current buttons as:", "将当前按钮保存为：" },
	{ "View full screen", "全屏查看" },
	{ "Use", "使用" },
	{ "Close", "关闭" },
	{ "The touch buttons could not be read.", "无法读取触摸按钮。" },
	{ "More", "更多" },
	{ "Picture", "图片" },
	{ "Only in multiplayer", "仅多人游戏" },
	{ "Only in single player", "仅单人游戏" },
	{ "Bright (additive)", "发光 (叠加)" },
	{ "Analog stick (_joy)", "模拟摇杆 (_joy)" },
	{ "Grid lines", "网格数" },
	{ "Default buttons", "默认按钮" },
	{ "Replace all buttons with the default ones? You can still undo it.", "用默认按钮替换全部按钮？之后仍可撤销。" },
	{ "Gyroscope...", "陀螺仪..." },
	{ "Reset sensitivity", "重置灵敏度" },
	{ "Nothing to copy", "没有可复制的内容" },
	{ "Lines copied: %d", "已复制 %d 行" },
	{ "This device does not allow copying", "此设备不允许复制" },
	{ "No matching lines", "没有匹配的行" },
	{ "Waiting for console text...", "正在等待控制台文本..." },
	{ "The game console can't be read on this device", "无法在此设备上读取游戏控制台" },
	{ "Type a command...", "输入命令..." },
	{ "Send", "发送" },
	{ "Clear log", "清空日志" },
	{ "Copy line", "复制此行" },
	{ "Text size:", "字体大小：" },
	{ "Style", "样式" },
	{ "Clear", "清空" },
	{ "Style A: rounded window", "样式A：圆角窗口" },
	{ "Style B: drop-down", "样式B：从顶部下拉" },
	{ "Style C: side buttons", "样式C：右侧按钮栏" },
	{ "Copy text", "复制文本" },
	{ "Customize touch buttons...", "自定义触摸按钮..." },
	{ "Position", "位置" },
	{ "Look", "外观" },
	{ "Layout", "布局" },
	{ "Choose a button", "选择一个按钮" },
	{ "Hide panel", "隐藏面板" },
	{ "Show panel", "显示面板" },
	{ "Look area", "视角区域" },
	{ "Walk area", "移动区域" },
	{ "Move a little", "微调位置" },
	{ "Hide this button", "隐藏此按钮" },
	{ "Lock the position", "锁定位置" },
	{ "Snap to the grid", "对齐网格" },
	{ "Use for all", "应用到全部" },
	{ "What the button does", "按钮的功能" },
	{ "Or write a console command", "或输入控制台命令" },
	{ "Tap once to hold, tap again to release", "点一次按住，再点一次松开" },
	{ "Slower aiming while pressed", "按住时瞄准变慢" },
	{ "Ready-made layouts and your profiles", "现成布局和你的配置" },
	{ "Load", "加载" },
	{ "Replace all buttons with this layout? You can still undo it.", "用此布局替换所有按钮？之后仍可撤销。" },
	{ "Size of all buttons", "所有按钮的大小" },
	{ "Opacity of all buttons", "所有按钮的不透明度" },
	{ "Swap left and right", "左右互换" },
	{ "Show hidden buttons", "显示隐藏的按钮" },
	{ "Tap a button on the screen to select it. Drag it to move it, drag the square at its corner to change its size.", "点按屏幕上的按钮进行选择。拖动按钮可移动，拖动角上的方块可改变大小。" },
	{ "Add", "添加" },
	{ "Copy", "复制" },
	{ "Undo", "撤销" },
	{ "Buttons:", "按钮数：" },
	{ "Save", "保存" },
	{ "Save the changes?", "保存更改？" },
	{ "Don't save", "不保存" },
	{ "This layout has no buttons.", "此布局没有按钮。" },
	{ "Fire", "开火" },
	{ "Second fire / zoom", "副攻击 / 开镜" },
	{ "Iron sight", "机械瞄具" },
	{ "Reload", "换弹" },
	{ "Jump", "跳跃" },
	{ "Duck (hold)", "下蹲 (按住)" },
	{ "Duck (tap on / off)", "下蹲 (点按切换)" },
	{ "Walk slowly", "慢走" },
	{ "Use / open door", "使用 / 开门" },
	{ "Drop weapon", "丢弃武器" },
	{ "Primary weapon", "主武器" },
	{ "Pistol", "手枪" },
	{ "Grenades", "手雷" },
	{ "C4 bomb", "C4 炸弹" },
	{ "Last weapon", "上一把武器" },
	{ "Next weapon", "下一个武器" },
	{ "Previous weapon", "前一个武器" },
	{ "Kick", "踢" },
	{ "Gun shove", "枪托推击" },
	{ "Slide", "滑铲" },
	{ "Teleport gate", "传送门" },
	{ "Wall portal", "墙面传送门" },
	{ "Third person camera", "第三人称视角" },
	{ "Gyroscope (hold)", "陀螺仪 (按住)" },
	{ "Flashlight", "手电筒" },
	{ "Night vision", "夜视仪" },
	{ "Spray logo", "喷漆" },
	{ "Voice chat", "语音聊天" },
	{ "Chat to everyone", "全体聊天" },
	{ "Chat to team", "队伍聊天" },
	{ "Radio", "无线电" },
	{ "Scoreboard", "计分板" },
	{ "Change team", "更换队伍" },
	{ "Bot menu", "机器人菜单" },
	{ "Command menu", "命令菜单" },
	{ "Game menu", "游戏菜单" },
	{ "Edit touch buttons", "编辑触摸按钮" },
	{ "Walk joystick", "移动摇杆" },
	{ "Direction pad", "方向键" },
	{ "Block size: 1", "方块大小：1" },
	{ "Block size: 0.5", "方块大小：0.5" },
	{ "Blocks of half the size, also stairs and slopes. Break takes away a small piece", "尺寸为一半的方块，也有楼梯和斜坡。破坏时每次去掉一小块" },
	{ "This block has no small size, choose another one", "此方块没有小尺寸，请选择其他方块" },
	{ "Too many different small blocks on this map", "此地图上不同的小方块太多" },
	{ "There is not enough room: a door needs 2 free blocks in width", "空间不足：门需要 2 格宽的空位" },
	{ "Doors open when somebody walks against them, and close by themselves.", "有人走近或按使用键时门会打开，然后自动关闭。" },
	{ "High grass hides a player. Put more of it on top to make it higher.", "很高的草可以遮住玩家。向上叠放会更高。" },
	{ "Wooden door", "木门" },
	{ "Iron door", "铁卷门" },
	{ "High grass", "很高的草" },
	{ "1 or 0.5", "1 或 0.5" },
	{ "Rename", "重命名" },
	{ "Build map", "建造地图" },
	{ "Build a map with blocks,\nsave it and play with bots", "用方块建造地图，\n保存后与机器人对战" },
	{ "My maps", "我的地图" },
	{ "New map", "新建地图" },
	{ "Edit map", "编辑地图" },
	{ "Duplicate", "复制" },
	{ "Rename map", "重命名地图" },
	{ "Create map", "创建地图" },
	{ "Map name", "地图名称" },
	{ "Ground", "初始地面" },
	{ "Sky", "天空" },
	{ "My map", "我的地图 1" },
	{ "Small (32 x 32)", "小 (32 x 32)" },
	{ "Medium (48 x 48)", "中 (48 x 48)" },
	{ "Unlimited (grows)", "无限（自动扩大）" },
	{ "Unlimited", "无限" },
	{ "Fixed", "不变" },
	{ "Map size", "地图大小" },
	{ "The map grows by itself when you come near its side", "靠近边缘时地图会自动扩大" },
	{ "This is the end of the world of the game: the map cannot grow further here", "已到游戏的边缘，这边不能再扩大" },
	{ "The map is too big for large blocks", "地图太大，不能使用大方块" },
	{ "Large (64 x 64)", "大 (64 x 64)" },
	{ "Flat grass", "平坦草地" },
	{ "Flat desert", "平坦沙漠" },
	{ "Hills", "山丘" },
	{ "Island", "岛屿" },
	{ "Sample: fort", "示例：堡垒" },
	{ "Day", "白天" },
	{ "Dusk", "黄昏" },
	{ "The map is kept in maps/studio. It is not shown in the list of Create Server. Large maps need a stronger phone.", "地图单独保存在 maps/studio 文件夹，不会显示在创建服务器的列表中。大地图需要性能更好的手机。" },
	{ "No map yet. Make one on the other page.", "还没有地图，请在旁边的页面创建。" },
	{ "Delete this map? It cannot be brought back.", "删除此地图？删除后无法恢复。" },
	{ "Making the map, please wait...", "正在生成地图，请稍候..." },
	{ "The map could not be opened.", "无法打开此地图。" },
	{ "The map could not be started. It needs solid blocks to stand on.", "无法启动地图。地图需要可站立的实心方块。" },
	{ "The map could not be saved (storage full or not writable)", "无法保存地图（存储已满或不可写）" },
	{ "blocks", "方块" },
	{ "Redo", "重做" },
	{ "Settings", "设置" },
	{ "Save and play", "保存并试玩" },
	{ "To menu", "返回菜单" },
	{ "Single block", "单个方块" },
	{ "Fill area", "填充区域" },
	{ "Copy area", "复制区域" },
	{ "Pick block", "拾取方块" },
	{ "Up", "上" },
	{ "Down", "下" },
	{ "Fly: On", "飞行：开" },
	{ "Fly: Off", "飞行：关" },
	{ "Place", "放置" },
	{ "Break", "破坏" },
	{ "Paste", "粘贴" },
	{ "All blocks", "全部方块" },
	{ "Block store", "方块仓库" },
	{ "All", "全部" },
	{ "Earth and rock", "土石" },
	{ "Building", "建筑" },
	{ "Decoration", "装饰" },
	{ "Devices", "装置" },
	{ "Selected", "已选" },
	{ "1 block", "1 格" },
	{ "Solid", "碰撞" },
	{ "Surface", "表面" },
	{ "Yes", "是" },
	{ "No", "否" },
	{ "Dirt", "泥土" },
	{ "Concrete", "混凝土" },
	{ "Wood", "木头" },
	{ "Metal", "金属" },
	{ "Tile", "瓷砖" },
	{ "Water", "水" },
	{ "Snow", "雪" },
	{ "To the quick bar", "放入快捷栏" },
	{ "Use now", "立即使用" },
	{ "Added to the quick bar", "已放入快捷栏" },
	{ "Grass block", "草方块" },
	{ "Stone blocks", "石块" },
	{ "Brick", "砖" },
	{ "Planks", "木板" },
	{ "Wooden crate", "木箱" },
	{ "Sandstone", "砂岩" },
	{ "Sand", "沙子" },
	{ "Tree trunk", "树干" },
	{ "Leaves", "树叶" },
	{ "Lamp", "灯" },
	{ "Gray brick", "灰砖" },
	{ "Water block", "水" },
	{ "CT spawn", "CT 出生点" },
	{ "T spawn", "T 出生点" },
	{ "Bomb site A", "炸弹点 A" },
	{ "Bomb site B", "炸弹点 B" },
	{ "Buy zone", "购买区" },
	{ "Ladder block", "梯子" },
	{ "Spawn points: one is enough, the others are put around it.", "出生点：每队一个即可，其余会自动排在周围。" },
	{ "Bomb site: 3 x 3 blocks. Without one there is no bomb on the map.", "炸弹点：3 x 3 格。没有炸弹点的地图没有炸弹。" },
	{ "Buy zone: 5 x 5 blocks. Without one, players buy where they spawn.", "购买区：5 x 5 格。不放置时在出生点购买。" },
	{ "Ladder: put it next to a wall, one above the other.", "梯子：靠墙放置，逐个向上叠。" },
	{ "Flying speed", "飞行速度" },
	{ "Look speed", "视角灵敏度" },
	{ "The new sky and the real shadows are seen when you play the map.", "新的天空和真实阴影在游玩地图时才会显示。" },
	{ "Save the map before leaving?", "离开前保存地图？" },
	{ "Leave the map builder?", "离开地图编辑器？" },
	{ "Leave", "离开" },
	{ "Map saved", "地图已保存" },
	{ "Making the map...", "正在生成地图..." },
	{ "There is no place to stand: put some solid blocks on the map first", "没有可站立的位置：请先放置一些实心方块" },
	{ "The copy that was saved automatically is open", "已打开自动保存的副本" },
	{ "Hold Place to build a row of blocks", "按住放置可连续放置方块" },
	{ "Place = first corner, then second corner. Break = clear the area", "放置 = 依次选两个角填充。破坏 = 依次选两个角清空" },
	{ "Place = first corner, second corner, then paste. Break = start again", "放置 = 选两个角，然后粘贴。破坏 = 重新选择" },
	{ "Place = take the block under the crosshair", "放置 = 拾取准星处的方块" },
	{ "Copied. Place = paste here", "已复制。点击粘贴放到其他位置" },
	{ "Whole block", "整块" },
	{ "Stairs", "楼梯" },
	{ "Slope", "斜坡" },
	{ "Gentle slope", "缓坡" },
	{ "Half block", "半块" },
	{ "Turn", "旋转" },
	{ "Block size", "方块大小" },
	{ "Small (fits the players)", "小（适合角色）" },
	{ "Large (first version)", "大（初版大小）" },
	{ "Stairs and slopes", "楼梯、斜坡" },
	{ "Low corner, then high corner: builds the whole stairs or ramp", "先选低角，再选高角：自动建成整段楼梯或坡道" },
	{ "This block has no stairs or slopes, choose another one", "此方块没有楼梯和斜坡，请换一种" },
	{ "Two blocks long: place the second one behind the first", "缓坡长两格：把第二块放在第一块后面" },
	{ "It goes up in the direction you look. Turn = another direction", "沿视线方向向上。点击旋转可改变方向" },
	{ "Small blocks: doors and halls must be 3 blocks high", "小方块：门和通道需要 3 格高" },
	{ "Light", "光照" },
	{ "Choose", "选择" },
	{ "Automatic", "自动" },
	{ "Choose the sky", "选择天空" },
	{ "The real shadows are seen when you play the map.", "真实的阴影在开始游戏后显示。" },
	{ "Plants", "植物" },
	{ "< Hide tools", "< 收起工具" },
	{ "Tools >", "工具 >" },
	{ "A part of it does not fit on the map", "有一部分超出地图" },
	{ "Advertising screen", "广告屏" },
	{ "Air conditioner", "空调外机" },
	{ "Ambulance", "救护车" },
	{ "Ancient tree", "古树" },
	{ "Apartment block", "公寓楼" },
	{ "Apartment window", "公寓窗户" },
	{ "Area: flat", "区域: 水平" },
	{ "Area: free", "区域: 自由" },
	{ "Area: upright", "区域: 竖直" },
	{ "Asphalt", "柏油路" },
	{ "Autumn leaves", "秋叶" },
	{ "Bamboo", "竹子" },
	{ "Bamboo grove", "竹林" },
	{ "Barbed wire", "铁丝网刺" },
	{ "Bars and wire join with each other. Players cannot pass, bullets go through.", "铁栏和铁网会自动相连。人不能通过, 子弹可以。" },
	{ "Bench", "长椅" },
	{ "Big cage", "大牢笼" },
	{ "Birch tree", "白桦树" },
	{ "Birch trunk", "白桦树干" },
	{ "Black car body", "黑色车身" },
	{ "Blue car", "蓝色汽车" },
	{ "Blue car body", "蓝色车身" },
	{ "Blue container", "蓝色集装箱" },
	{ "Blue neon", "蓝色霓虹" },
	{ "Blue wall", "蓝色墙" },
	{ "Box truck", "货车" },
	{ "Broadleaf tree", "大树" },
	{ "Build with block size 0.5 and slopes for a fine car body.", "用 0.5 大小的方块和斜坡可以做出精细的车身。" },
	{ "Bulbs of the street lamps and neon give light.", "路灯和霓虹会发光。" },
	{ "Bus", "公交车" },
	{ "Bus stop", "公交车站" },
	{ "Cage", "牢笼" },
	{ "Cage bars", "铁栏" },
	{ "Cage door", "牢门" },
	{ "Cage door: opens when somebody walks against it.", "牢门: 有人走近就会打开。" },
	{ "Car glass", "车窗玻璃" },
	{ "Cars", "车辆" },
	{ "Cherry tree", "樱花树" },
	{ "City", "城市" },
	{ "Container truck", "集装箱卡车" },
	{ "Containers", "集装箱堆" },
	{ "Crossroads", "十字路口" },
	{ "Curb", "路边石" },
	{ "Dark leaves", "深绿树叶" },
	{ "Dead tree", "枯树" },
	{ "Fern", "蕨" },
	{ "Fire hydrant", "消防栓" },
	{ "Flat area: both corners at the same height, also in the air", "水平区域: 两个角在同一高度, 空中也可以" },
	{ "Flip", "翻转" },
	{ "Flower bed", "花坛" },
	{ "Flower meadow", "花草地" },
	{ "Fountain", "喷泉" },
	{ "Granite", "花岗石" },
	{ "Green container", "绿色集装箱" },
	{ "Green wall", "绿色墙" },
	{ "Headlight", "车头灯" },
	{ "Houses", "房屋" },
	{ "Hydrangea", "绣球花" },
	{ "Kiosk", "小卖部" },
	{ "Lavender", "薰衣草" },
	{ "Light leaves", "浅绿树叶" },
	{ "Lily", "百合" },
	{ "Lit apartment window", "亮灯的窗户" },
	{ "Manhole cover", "井盖" },
	{ "Maple tree", "枫树" },
	{ "Marigold", "万寿菊" },
	{ "Models", "模型" },
	{ "Motorbike", "摩托车" },
	{ "Mushrooms", "蘑菇" },
	{ "Office glass", "办公楼玻璃" },
	{ "Office tower", "办公楼" },
	{ "Old tree bark", "老树皮" },
	{ "Other model", "其他模型" },
	{ "Palm tree", "棕榈树" },
	{ "Palm trunk", "棕榈树干" },
	{ "Parquet", "木地板" },
	{ "Pickup truck", "皮卡" },
	{ "Pine needles", "松针" },
	{ "Pine tree", "松树" },
	{ "Pink neon", "粉色霓虹" },
	{ "Pink wall", "粉色墙" },
	{ "Place = put the model here. Turn it with the buttons on the left", "放置 = 把模型放在这里。用左边的按钮旋转" },
	{ "Players and bullets go through plants. High grass hides a player, put more of it on top to make it higher.", "人和子弹可以穿过植物。高草能藏人, 往上叠可以更高。" },
	{ "Police car", "警车" },
	{ "Press Turn until it lies the way you want", "按旋转, 直到方向合适" },
	{ "Prison yard", "监狱院子" },
	{ "Put away", "收起模型" },
	{ "Put many of them all over the map, at least 8. The game takes one far from the enemies.", "在地图各处多放一些, 至少 8 个。游戏会选离敌人远的。" },
	{ "Radiator grille", "车头格栅" },
	{ "Random spawn: anybody can start here in the modes with random starts (DM, Gun Random).", "随机出生点: 在随机出生的模式 (DM, 随机武器) 中, 任何人都可能在这里出生。" },
	{ "Ready-made cages are in Models, tab Street and cage.", "现成的牢笼在模型的街道和牢笼里。" },
	{ "Ready-made models", "现成模型" },
	{ "Red car", "红色汽车" },
	{ "Red car body", "红色车身" },
	{ "Red container", "红色集装箱" },
	{ "Red floor tiles", "红色地砖" },
	{ "Red tulips", "红色郁金香" },
	{ "Road line", "道路标线" },
	{ "Road lines and crossings are put down in the direction you look. Turn = the other way", "标线按你看的方向放置。旋转 = 另一个方向" },
	{ "Road sign", "路牌" },
	{ "Roller shutter", "卷帘门" },
	{ "Round block", "圆形方块" },
	{ "Rounded corner", "圆角" },
	{ "Shop", "商店" },
	{ "Sidewalk", "人行道" },
	{ "Small cage", "小牢笼" },
	{ "Steel plate", "钢板" },
	{ "Steel pole", "钢柱" },
	{ "Straight road", "直路" },
	{ "Street and cage", "街道和牢笼" },
	{ "Street lamp", "路灯" },
	{ "Street lamp post", "路灯柱" },
	{ "Sunflower", "向日葵" },
	{ "Tail light", "车尾灯" },
	{ "Taxi", "出租车" },
	{ "Tiled-roof house", "瓦房" },
	{ "Touch a model, then Place puts it on the map. It can be changed afterwards like all blocks.", "选择模型, 然后按放置放到地图上。之后可以像普通方块一样修改。" },
	{ "Touch a slot, then a block:", "先点格子, 再点方块:" },
	{ "it goes into that slot", "方块会放入那个格子" },
	{ "Town house", "联排房屋" },
	{ "Traffic cone", "路锥" },
	{ "Traffic light", "红绿灯" },
	{ "Traffic lights", "红绿灯柱" },
	{ "Trash can", "垃圾桶" },
	{ "Trees", "树木" },
	{ "Tyre rubber", "轮胎橡胶" },
	{ "Upright area: first corner on the ground, then look up and place the second corner", "竖直区域: 先放第一个角, 再向上看放第二个角" },
	{ "Upright half", "竖半块" },
	{ "Upside down", "上下翻转" },
	{ "Vehicles", "车辆" },
	{ "Vines", "藤蔓" },
	{ "Warehouse", "仓库" },
	{ "Wheat", "小麦" },
	{ "Wheel", "车轮" },
	{ "Wheel: half a block thick. Any block can also be round: shape Round block.", "车轮厚半块。任何方块都可以变圆: 选圆形方块。" },
	{ "White car body", "白色车身" },
	{ "White wall", "白色墙" },
	{ "Willow", "柳树" },
	{ "Wire fence", "铁网" },
	{ "Yellow car body", "黄色车身" },
	{ "Yellow road line", "黄色标线" },
	{ "Yellow tulips", "黄色郁金香" },
	{ "Yellow wall", "黄色墙" },
	{ "Young tree", "小树" },
	{ "Zebra crossing", "斑马线" },
	{ "Bookshelf", "书架" },
	{ "Hay bale", "草捆" },
	{ "Mossy stone", "苔石" },
	{ "Painted tiles", "花砖" },
	{ "Checkered tiles", "格子砖" },
	{ "Marble", "大理石" },
	{ "Red cloth", "红布" },
	{ "Blue cloth", "蓝布" },
	{ "Warning stripes", "警示条" },
	{ "Roof tiles", "屋瓦" },
	{ "Sandbags", "沙袋" },
	{ "Ammo crate", "弹药箱" },
	{ "Flower hedge", "花篱" },
	{ "Glass", "玻璃" },
	{ "Neon lamp", "白灯" },
	{ "Wooden fence", "木栅栏" },
	{ "Metal railing", "铁栏杆" },
	{ "Window", "窗户" },
	{ "Barrel", "木桶" },
	{ "Cardboard box", "纸箱" },
	{ "Table", "木桌" },
	{ "Lantern", "灯笼" },
	{ "Red carpet", "红地毯" },
	{ "Blue carpet", "蓝地毯" },
	{ "Roses", "玫瑰" },
	{ "Daisies", "雏菊" },
	{ "Tall grass", "高草" },
	{ "Bush", "灌木" },
	{ "Reed", "芦苇" },
	{ "Water: players can swim in it, and it falls down where its side is open.", "水：可以游泳，侧面敞开时会像瀑布一样流下。" },
	{ "Fences, railings and windows join with the blocks next to them.", "栅栏、栏杆和窗户会自动与旁边的方块相连。" },
	{ "Glass and windows break when they are shot, and are whole again in the next round.", "玻璃和窗户被击中会破碎，下一回合恢复。" },
	{ "Lamps and lanterns light the blocks around them.", "灯和灯笼会照亮周围的方块。" },
	{ "Players and bullets go through plants.", "玩家和子弹可以穿过植物。" },
	{ "Gloves", "手套" },
	{ "Change gloves...", "更换手套..." },
	{ "Male hands", "男手" },
	{ "Female hands", "女手" },
	{ "Glove", "手套" },
	{ "Usual hands", "默认手" },
	{ "No picture", "没有图片" },
	{ "Inspect weapon", "查看武器" },
	{ "Inventory", "装备" },
	{ "Knife skin", "刀" },
	{ "Usual knife", "默认刀" },
	{ "Guns", "枪" }, // [gunskin]
	{ "Usual gun", "默认枪" }, // [gunskin]
	{ "Show in 3D", "显示 3D" }, // [gunskin]
	{ "Hide 3D", "关闭 3D" }, // [gunskin]
	{ "Skin design", "外观设计" }, // [gunskin]
	{ "Ready patterns", "现成图案" }, // [gunskin]
	{ "Stickers", "贴纸" }, // [gunskin]
	{ "Draw", "手绘" }, // [gunskin]
	{ "Layers", "图片列表" }, // [gunskin]
	{ "Brush", "画刷" }, // [gunskin]
	{ "Spray", "喷漆" }, // [gunskin]
	{ "Eraser", "擦除" }, // [gunskin]
	{ "Pour color", "填充" }, // [gunskin]
	{ "Take a color from the gun", "从枪上取色" }, // [gunskin]
	{ "Close without saving the skin?", "不保存外观并关闭？" }, // [gunskin]
	{ "Go on", "继续" }, // [gunskin]
	{ "Reading the gun...", "正在读取模型..." }, // [gunskin]
	{ "Save skin", "保存外观" }, // [gunskin]
	{ "See from the side", "侧面查看" }, // [gunskin]
	{ "See in the hand", "手持查看" }, // [gunskin]
	{ "Whole gun", "整把枪" }, // [gunskin]
	{ "Drag: move", "拖动：移动" }, // [gunskin]
	{ "Drag: turn", "拖动：旋转" }, // [gunskin]
	{ "Strokes", "手绘" }, // [gunskin]
	{ "Sticker", "贴纸" }, // [gunskin]
	{ "hidden", "已隐藏" }, // [gunskin]
	{ "Hue", "色相" }, // [gunskin]
	{ "Strength of the colors", "颜色强度" }, // [gunskin]
	{ "Size of the pattern", "图案大小" }, // [gunskin]
	{ "Keep the usual picture", "保留原图" }, // [gunskin]
	{ "One color for the whole gun:", "整把枪一种颜色：" }, // [gunskin]
	{ "+ Your words", "+ 你的文字" }, // [gunskin]
	{ "+ Your picture", "+ 你的图片" }, // [gunskin]
	{ "Mirror", "左右镜像" }, // [gunskin]
	{ "Double", "复制" }, // [gunskin]
	{ "Tap a sticker to put it on the gun, then drag it to its place.", "点一个贴纸贴到枪上，然后拖到需要的位置。" }, // [gunskin]
	{ "Guns use one picture for both sides: the other side shows it mirrored.", "枪的两侧用同一个图：另一侧会显示镜像的图。" }, // [gunskin]
	{ "Your words (up to 20 letters):", "你的文字（最多 20 个字）：" }, // [gunskin]
	{ "Put it on the gun", "贴到枪上" }, // [gunskin]
	{ "Back", "返回" }, // [gunskin]
	{ "No pictures yet. Copy .png, .tga or .bmp files (up to 2048x2048) to cstrike/models/skin/sticker/ on the phone, then press \"Read again\".", "没有图片。把 .png、.tga 或 .bmp 文件（最大 2048x2048）放到手机的 cstrike/models/skin/sticker/，然后点\"重新读取\"。" }, // [gunskin]
	{ "Read again", "重新读取" }, // [gunskin]
	{ "Drag on the gun to draw, next to the gun to turn it.", "在枪上拖动是绘画，在枪外拖动是旋转。" }, // [gunskin]
	{ "The buttons + and - bring the gun closer for small details.", "用 + 和 - 放大或缩小来画细节。" }, // [gunskin]
	{ "Softness", "边缘宽度" }, // [gunskin]
	{ "Show", "显示" }, // [gunskin]
	{ "One down", "下移" }, // [gunskin]
	{ "One up", "上移" }, // [gunskin]
	{ "Left is the bottom layer, right is on top.", "左边在底下，右边在上面。" }, // [gunskin]
	{ "Name of the skin:", "外观名称：" }, // [gunskin]
	{ "Saving...", "正在保存..." }, // [gunskin]
	{ "The skin could not be saved, is the memory full?", "外观无法保存，存储空间可能已满。" }, // [gunskin]
	{ "The model of this gun was not found", "找不到这个模型" }, // [gunskin]
	{ "The pictures of this model are in a second file, it cannot be changed", "这个模型的图片在另一个文件中，无法修改" }, // [gunskin]
	{ "Usual look", "原样" }, // [gunskin]
	{ "Camouflage", "沙漠草地" }, // [gunskin]
	{ "Tiger", "黄黑条纹" }, // [gunskin]
	{ "Lava", "火石" }, // [gunskin]
	{ "Sunset", "黄昏" }, // [gunskin]
	{ "Pure gold", "黄金" }, // [gunskin]
	{ "Cherry blossom", "花" }, // [gunskin]
	{ "Hexagon", "多边形" }, // [gunskin]
	{ "Cracked ice", "雪地" }, // [gunskin]
	{ "One color", "单色" }, // [gunskin]
	{ "Another model: put it into models/skin and write it in skin.txt:", "其他模型：放入 models/skin 并写入 skin.txt：" }, // [gunskin]
	{ "Glossy", "亮面" }, // [gunskin]
	{ "Speed lines", "速度线" }, // [gunskin]
	{ "Candy red", "亮红" }, // [gunskin]
	{ "Piano black", "亮黑" }, // [gunskin]
	{ "Chrome", "镜面" }, // [gunskin]
	{ "Rose gold", "玫瑰金" }, // [gunskin]
	{ "Infected", "感染" }, // [gunskin]
	{ "Making the picture...", "正在生成图片..." }, // [gunskin]
	{ "Drag to turn the gun", "拖动旋转" }, // [gunskin]
	{ "own work", "自制" }, // [gunskin]
	{ "+ New skin", "+ 新建外观" }, // [gunskin]
	{ "Equipment", "装备" }, // [gunskin]
	{ "Collection", "外观" }, // [gunskin]
	{ "Design", "设计" }, // [gunskin]
	{ "Pistols", "手枪" }, // [gunskin]
	{ "SMG, shotguns", "冲锋枪、霰弹枪" }, // [gunskin]
	{ "Rifles", "步枪" }, // [gunskin]
	{ "Knife in use", "当前刀" }, // [gunskin]
	{ "Gloves in use", "当前手套" }, // [gunskin]
	{ "Male", "男" }, // [gunskin]
	{ "+ Skin", "+ 新建" }, // [gunskin]
	{ "Skins", "外观" }, // [gunskin]
	{ "Use it", "使用" }, // [gunskin]
	{ "Use this skin", "使用" }, // [gunskin]
	{ "Edit the design", "编辑" }, // [gunskin]
	{ "From the side", "侧面" }, // [gunskin]
	{ "In the hand", "手持" }, // [gunskin]
	{ "1. Choose a gun or a knife", "1. 选择武器" }, // [gunskin]
	{ "2. Choose the model", "2. 选择模型" }, // [gunskin]
	{ "3. Start with", "3. 开始" }, // [gunskin]
	{ "Nothing on it", "无" }, // [gunskin]
	{ "Random pattern", "随机" }, // [gunskin]
	{ "+ Add", "+ 添加" }, // [gunskin]
	{ "Submachine guns", "冲锋枪" }, // [gunskin]
	{ "Shotguns", "霰弹枪" }, // [gunskin]
	{ "Edit", "编辑" }, // [gunskin]
	{ "Delete this skin? It cannot be brought back.", "删除这个外观？删除后无法恢复。" }, // [gunskin]
	{ "This model cannot be shown", "该模型不能显示（文件已坏）" }, // [gunskin]
	{ "In the list but not found:", "列表中的文件不能用：" }, // [gunskin]
	{ "Making old skins smaller, files left:", "Đang nén skin cũ, còn số file:" }, // [gunskin]
	{ "This needs the new client library.", "需要新的客户端文件。" },
	{ "No gloves in the list. The pictures are models/texture/hands/#M_S_1.bmp, #M_S_2.bmp...", "列表中没有手套。图片放到 models/texture/hands/，文件名 #M_S_1.bmp、#M_S_2.bmp..." },
	{ "No gloves in the list. The pictures are models/texture/hands/#F_S_1.bmp, #F_S_2.bmp...", "列表中没有手套。图片放到 models/texture/hands/，文件名 #F_S_1.bmp、#F_S_2.bmp..." },
	{ "Only gloves written in hands.txt in the same folder are shown, for example: 1 Red black", "只显示 hands.txt 中的手套，例如：1 Red" },
	{ "Only knives written in knife.txt in the same folder are shown, for example: 1 Bayonet", "只显示 knife.txt 中的刀，例如：1 Bayonet" },
	{ "Buy menu", "购买武器" },
	{ "Auto buy ammo", "自动购买弹药" },
	{ "Other style", "切换样式" },
	{ "Rifles and snipers", "步枪与狙击枪" },
	{ "SMG, shotguns, M249", "冲锋枪、霰弹枪、M249" },
	{ "Current inventory", "当前装备" },
	{ "Buy time left", "剩余购买时间" },
	{ "Re-buy previous", "重复上次购买" },
	{ "Weapon", "武器" },
	{ "Go back", "返回" },
	{ "Snipers", "狙击步枪" },
	{ "Exit menu", "退出" },
	{ "Kevlar", "防弹衣" },
	{ "Kevlar + Helmet", "防弹衣+头盔" },
	{ "HE Grenade", "高爆手雷" },
	{ "Flashbang", "闪光弹" },
	{ "Smoke Grenade", "烟雾弹" },
	{ "Night Vision", "夜视仪" },
	{ "Defuse Kit", "拆弹工具" },
	{ "Tactical Shield", "战术盾牌" },
	{ "Quick menu", "快速菜单" },
	{ "Adjust iron sight", "调整机械瞄具" },
	{ "Dropped guns disappear after", "地上武器消失时间" },
	{ "Until the next round", "到本局完" },
	{ "At once", "立即" },
	{ "%d s", "%d 秒" },
	{ "Map light", "地图亮度" },
	{ "Aim assist", "自动瞄准" },
	{ "Noclip", "穿墙飞行" },
	{ "Gun sway", "武器晃动" },
	{ "Dropped guns disappear", "地上武器消失" },
	{ "Noclip, guns: only on your own server", "穿墙、地上武器：只在自己的服务器" },
	{ "Main menu", "主菜单" },
	{ "Quit game now", "立即退出" },
	{ "Back to the match", "返回游戏" },
	{ "Tracers and smoke", "弹道和烟雾" },
	{ "Bullet tracers", "弹道" },
	{ "Tracer brightness", "弹道亮度" },
	{ "Tracer width", "弹道宽度" },
	{ "Tracer length", "弹道长度" },
	{ "Tracer color", "弹道颜色" },
	{ "Muzzle smoke", "枪口烟雾" },
	{ "Smoke size", "烟雾大小" },
	{ "Smoke density", "烟雾强度" },
	{ "Smoke duration", "烟雾时间" },
	{ "Streak", "黄光" },
	{ "Flash", "闪" },
	{ "Neon", "Neon" },
	{ "Smoky", "烟雾" },
	{ "Mine", "自己" },
	{ "My own tracers", "自己的弹道" },
	{ "Shoot to see the change", "射击后可看到变化" },
	{ "Hold to aim (sniper)", "按住瞄准松开射击" },
	{ "Adjust the HUD", "调整HUD" },
	{ "Picture and textures", "画面和纹理" },
	{ "Sharper map textures", "地图纹理细节" },
	{ "Picture shape", "画面尺寸" },
	{ "Like the screen", "原始" },
	{ "Faint", "低" },
	{ "Strong", "高" },
	{ "Stretch over the whole screen", "拉宽填满全屏" },
	{ "Off: black bars at the sides", "关：两边黑边" },
	{ "Win banner", "YOU WIN 标题" },
	{ "Old client library: this does nothing", "客户端无效" },
	{ "Score board", "计分板" },
	{ "Health and armor", "生命和护具" },
	{ "Ammo count", "弹药" },
	{ "Left - right", "左右位置" },
	{ "Up - down", "上下位置" },
	{ "Shown while you are alive", "存活时显示" },
	{ "Shown with a gun in your hand", "持枪时显示" },
	{ "The old style cannot be moved. Choose the new style.", "原版不能移动" },
	{ "Old", "原版" },
	{ "New", "新" },
	{ "Dark shade", "深色背景" },
};

// Advanced Settings window: English text -> Chinese (the window has its own
// Vietnamese / English texts, Chinese is looked up from the English one)
static const pcLangPair_t s_pcLangZhAdv[] =
{
	{ "Square", "方形" },
	{ "Round", "圆形" },
	{ "Original", "原色" },
	{ "Green", "绿" },
	{ "Yellow", "黄" },
	{ "Blue", "蓝" },
	{ "Gray", "灰" },
	{ "Dim black", "淡黑" },
	{ "Black", "黑" },
	{ "None", "无" },
	{ "Dark green", "深绿" },
	{ "Dark brown", "深棕" },
	{ "Orange", "橙" },
	{ "White", "白" },
	{ "Red", "红" },
	{ "Minimap", "小地图" },
	{ "Ragdoll", "布娃娃" },
	{ "Enable minimap", "启用小地图" },
	{ "Shape", "形状" },
	{ "Size", "大小" },
	{ "Auto", "自动" },
	{ "Range", "范围" },
	{ "Opacity", "不透明度" },
	{ "Tint", "染色" },
	{ "Background", "背景" },
	{ "Border", "边框" },
	{ "Icons instead of dots", "用图标代替圆点" },
	{ "Icon size", "图标大小" },
	{ "Show bomb sites A / B", "显示炸弹点 A / B" },
	{ "Hand set", "手臂套装" },
	{ "Forward / back", "枪 前 / 后" },
	{ "Left / right", "枪 左 / 右" },
	{ "Up / down", "枪 上 / 下" },
	{ "Weapon opacity", "武器不透明度" },
	{ "Walk bob", "走路晃动" },
	{ "Bob strength", "晃动幅度" },
	{ "Turn sway", "转身惯性" },
	{ "Sway strength", "惯性幅度" },
	{ "Male hands", "男性手臂" },
	{ "Female hands", "女性手臂" },
	{ "Hands", "手臂类型" },
	{ "Male hands tattoo", "男性手臂纹身" },
	{ "Female hands tattoo", "女性手臂纹身" },
	{ "Off", "关" },
	{ "Medium", "中" },
	{ "Smooth", "平滑" },
	{ "Shadow type", "阴影类型" },
	{ "Detail", "细节" },
	{ "Edge smoothing", "边缘平滑" },
	{ "Weapon shadow", "武器阴影" },
	{ "Light direction X", "光照方向 X" },
	{ "Light direction Y", "光照方向 Y" },
	{ "Legs", "腿部" },
	{ "+ Belly", "+ 腹部" },
	{ "+ Chest", "+ 胸部" },
	{ "Show lower body", "显示下半身" },
	{ "Visible part", "可见部分" },
	{ "Body offset", "身体偏移" },
	{ "Enable ragdoll", "启用布娃娃物理" },
	{ "Death knockback", "死亡击退" },
	{ "Bullet / HE force", "子弹 / 手雷冲击力" },
	{ "Ground friction", "地面摩擦" },
	{ "Fall spin", "倒地旋转" },
	{ "Warm white", "暖白" },
	{ "Cold white", "冷白" },
	{ "Light green", "浅绿" },
	{ "HL2 flashlight", "HL2 手电筒" },
	{ "Cone angle", "光锥角度" },
	{ "Intensity", "强度" },
	{ "Light color", "光照颜色" },
	{ "Follow lag", "跟随延迟" },
	{ "Light spot", "光斑" },
	{ "Hands light", "照亮手臂" },
	{ "Map brightness", "地图亮度" },
	{ "Text menu buttons", "文字菜单按钮" },
	{ "Menu font", "菜单字体" },
	{ "Real map image instead of the classic radar", "用真实地图图像代替经典雷达" },
	{ "Map image comes from overviews/<map>.bmp, icons from resource/hud/radar/*.tga.", "地图图像来自 overviews/<地图>.bmp，图标来自 resource/hud/radar/*.tga。" },
	{ "Hands & gun", "手臂和枪" },
	{ "Hands, weapon position and motion", "手臂、武器位置和动作" },
	{ "Hands come from models/hand/v_hand_N.mdl. Offsets follow the weapon's own axes.", "手臂来自 models/hand/v_hand_N.mdl。偏移按武器自身的坐标轴计算。" },
	{ "CSO hands", "CSO 手臂" },
	{ "Male / female CSO hands and their tattoos", "男 / 女 CSO 手臂及纹身" },
	{ "For CSO / CSBTE weapons with cso_highq_hand / cso_girl_hand hands. Tattoos come from models/texture/hands/.", "用于带 cso_highq_hand / cso_girl_hand 手臂的 CSO / CSBTE 武器。纹身来自 models/texture/hands/。" },
	{ "Shadows", "阴影" },
	{ "Player and weapon shadows on the ground", "玩家和武器在地面上的阴影" },
	{ "Rows below the type only work with \"Shape\" shadows. Lower the detail to 96 on slow devices.", "类型下方的选项仅对“形状”阴影有效。低配设备请把细节调到 96。" },
	{ "Lower body", "下半身" },
	{ "See your legs and belly when looking down", "低头时能看到自己的腿和腹部" },
	{ "Raise the body offset to 12 - 16 if the thighs clip into the camera.", "如果大腿穿进镜头，请把身体偏移调到 12 - 16。" },
	{ "Physics bodies as soon as a player dies", "玩家死亡后立即变为物理尸体" },
	{ "Knockback 0.2 - 0.3 only tips the body over. Bullet force multiplies the knockback.", "击退 0.2 - 0.3 只会让尸体倒下。子弹冲击力会放大击退。" },
	{ "Cone flashlight like Half-Life 2", "类似半条命 2 的锥形手电筒" },
	{ "Toggle with impulse 100. The server needs mp_flashlight 1.", "用 impulse 100 开关。服务器需要 mp_flashlight 1。" },
	{ "Map light", "地图光照" },
	{ "Brightness of all map lights", "所有地图灯光的亮度" },
	{ "0 = pitch black, 1 = normal, 2 - 3 = very bright. Flashlight still works in the dark.", "0 = 全黑，1 = 正常，2 - 3 = 非常亮。黑暗中手电筒仍可使用。" },
	{ "missing", "缺失" },
	{ "On", "开" },
	{ "Default (Fira Sans)", "默认 (Fira Sans)" },
	{ "files", "个文件" },
	{ "ADVANCED SETTINGS", "高级设置" },
	{ "features added to cs16-client", "cs16-client 新增功能" },
	{ "PREVIEW", "预览" },
	{ "Player model (gsg9) - drag to rotate", "角色模型 (gsg9) - 拖动旋转" },
	{ "Each row shows its console command - changes apply instantly", "每行都显示对应的控制台命令 - 修改立即生效" },
	{ "Defaults", "默认" },
	{ "Cancel", "取消" },
	{ "Apply", "应用" },
	{ "Advanced Settings", "高级设置" },
	{ "Default", "默认" },
	{ "%s not found", "未找到 %s" },
	{ "Selected hand texture", "当前手臂纹理" },
	{ "English", "English" },
	{ "Show names above heads", "头顶显示名字" },
	{ "Text size", "文字大小" },
	{ "Max distance", "最大距离" },
	{ "No limit", "无限制" },
	{ "Show through walls", "穿墙显示" },
	{ "Show enemy names", "显示敌人名字" },
	{ "Box opacity", "底框不透明度" },
	{ "No box", "无底框" },
	{ "Height above head", "头顶高度" },
	{ "Name tags", "头顶名字" },
	{ "[BOT] / [PLAYER] names above the heads, also behind walls", "[BOT] / [PLAYER] 名字显示在角色头顶，可穿墙显示" },
	{ "Text gets smaller far away. Console command: cl_nametags_size 2", "距离越远文字越小。控制台命令：cl_nametags_size 2" },
	{ "Preview", "预览" },
};

// letters put into the menu fonts while the menu is in Chinese (sorted)
static const uint32_t s_pcZhChars[] =
{
	0x00B7, 0x201C, 0x201D, 0x2026, 0x3001, 0x3002, 0x300A, 0x300B, 0x3010, 0x3011, 0x4E00, 0x4E07,
	0x4E09, 0x4E0A, 0x4E0B, 0x4E0D, 0x4E0E, 0x4E13, 0x4E18, 0x4E1D, 0x4E22, 0x4E24, 0x4E2A, 0x4E2D,
	0x4E3A, 0x4E3B, 0x4E49, 0x4E4B, 0x4E50, 0x4E5F, 0x4E66, 0x4E70, 0x4E8C, 0x4E8E, 0x4E92, 0x4E95,
	0x4E9B, 0x4EA1, 0x4EA4, 0x4EAE, 0x4EBA, 0x4EC5, 0x4ECD, 0x4ECE, 0x4ED3, 0x4ED6, 0x4ED8, 0x4EE3,
	0x4EE4, 0x4EE5, 0x4EEA, 0x4EF0, 0x4EF6, 0x4EFB, 0x4F0D, 0x4F1A, 0x4F20, 0x4F24, 0x4F3C, 0x4F3D,
	0x4F4D, 0x4F4E, 0x4F4F, 0x4F53, 0x4F55, 0x4F59, 0x4F5C, 0x4F60, 0x4F7F, 0x4F8B, 0x4F9D, 0x4FA7,
	0x4FDD, 0x4FE1, 0x4FEE, 0x4FEF, 0x500D, 0x5012, 0x5019, 0x503C, 0x503E, 0x504F, 0x505A, 0x50A8,
	0x50CF, 0x5141, 0x5145, 0x5148, 0x5149, 0x514D, 0x5165, 0x5168, 0x516C, 0x5173, 0x5176, 0x5177,
	0x5178, 0x5185, 0x518D, 0x5199, 0x519B, 0x51B2, 0x51B7, 0x51BB, 0x51C6, 0x51DD, 0x51FA, 0x51FB,
	0x5200, 0x5206, 0x5207, 0x5217, 0x5218, 0x5219, 0x521B, 0x521D, 0x5220, 0x522B, 0x5230, 0x5236,
	0x5237, 0x523A, 0x524D, 0x5269, 0x526F, 0x529B, 0x529E, 0x529F, 0x52A0, 0x52A1, 0x52A8, 0x5305,
	0x5316, 0x5339, 0x533A, 0x5341, 0x534A, 0x534F, 0x5353, 0x5355, 0x5356, 0x5361, 0x5373, 0x5377,
	0x5386, 0x539A, 0x539F, 0x53BB, 0x53C2, 0x53CA, 0x53CB, 0x53CD, 0x53D1, 0x53D6, 0x53D7, 0x53D8,
	0x53E0, 0x53E3, 0x53E4, 0x53E6, 0x53EA, 0x53EF, 0x53F0, 0x53F2, 0x53F3, 0x53F6, 0x5404, 0x5408,
	0x540C, 0x540D, 0x540E, 0x5411, 0x5417, 0x5426, 0x542F, 0x544A, 0x5458, 0x5468, 0x547D, 0x548C,
	0x5546, 0x55B7, 0x5668, 0x56DE, 0x56E2, 0x56F0, 0x56F4, 0x56FE, 0x5706, 0x5708, 0x571F, 0x5728,
	0x5730, 0x573E, 0x5740, 0x574F, 0x5750, 0x5757, 0x575B, 0x5761, 0x5766, 0x5782, 0x5783, 0x578B,
	0x5792, 0x57CE, 0x57DF, 0x5806, 0x5821, 0x586B, 0x5899, 0x589E, 0x58F0, 0x5904, 0x5907, 0x590D,
	0x5916, 0x591A, 0x591C, 0x5927, 0x5929, 0x592A, 0x5931, 0x5934, 0x5939, 0x5957, 0x5973, 0x597D,
	0x5982, 0x59CB, 0x5A03, 0x5B50, 0x5B57, 0x5B58, 0x5B89, 0x5B8C, 0x5B9A, 0x5B9E, 0x5BA2, 0x5BA4,
	0x5BB3, 0x5BB6, 0x5BB9, 0x5BBD, 0x5BC6, 0x5BD3, 0x5BF8, 0x5BF9, 0x5BFC, 0x5BFF, 0x5C04, 0x5C06,
	0x5C0F, 0x5C11, 0x5C31, 0x5C38, 0x5C3A, 0x5C3E, 0x5C40, 0x5C45, 0x5C4B, 0x5C4F, 0x5C5E, 0x5C71,
	0x5C7F, 0x5C97, 0x5C9B, 0x5CA9, 0x5DE5, 0x5DE6, 0x5DF1, 0x5DF2, 0x5E02, 0x5E03, 0x5E18, 0x5E26,
	0x5E27, 0x5E38, 0x5E42, 0x5E45, 0x5E55, 0x5E72, 0x5E73, 0x5E76, 0x5E7F, 0x5E93, 0x5E94, 0x5E95,
	0x5E97, 0x5EA6, 0x5EF6, 0x5EFA, 0x5F00, 0x5F03, 0x5F0F, 0x5F39, 0x5F3A, 0x5F53, 0x5F62, 0x5F71,
	0x5F80, 0x5F84, 0x5F85, 0x5F88, 0x5FAE, 0x5FC3, 0x5FD7, 0x5FEB, 0x5FFD, 0x6016, 0x6027, 0x6050,
	0x6062, 0x606F, 0x60E9, 0x60EF, 0x610F, 0x611F, 0x6162, 0x620F, 0x6210, 0x6211, 0x6216, 0x6218,
	0x6237, 0x623F, 0x6240, 0x624B, 0x624D, 0x6253, 0x6258, 0x6269, 0x627E, 0x6280, 0x628A, 0x62A4,
	0x62C6, 0x62C9, 0x62D6, 0x62DF, 0x62E9, 0x62FE, 0x6301, 0x6307, 0x6309, 0x632F, 0x6346, 0x6362,
	0x636E, 0x6377, 0x6389, 0x6392, 0x63A5, 0x63A7, 0x63A8, 0x63CF, 0x63D0, 0x6447, 0x6469, 0x6478,
	0x649E, 0x64A4, 0x64CD, 0x64E6, 0x652F, 0x6536, 0x6539, 0x653B, 0x653E, 0x6548, 0x654C, 0x654F,
	0x6551, 0x655E, 0x6563, 0x6570, 0x6574, 0x6587, 0x6591, 0x6597, 0x659C, 0x65AD, 0x65B0, 0x65B9,
	0x65C1, 0x65CB, 0x65E0, 0x65E5, 0x65F6, 0x660E, 0x660F, 0x661F, 0x662F, 0x663E, 0x6643, 0x665A,
	0x666E, 0x666F, 0x6696, 0x6697, 0x66F4, 0x66FF, 0x6700, 0x6709, 0x670D, 0x6728, 0x672A, 0x672C,
	0x672F, 0x673A, 0x6740, 0x6746, 0x6761, 0x6765, 0x677E, 0x677F, 0x6797, 0x679C, 0x67AA, 0x67AB,
	0x67AF, 0x67B6, 0x67C4, 0x67CF, 0x67D3, 0x67E5, 0x67F1, 0x67F3, 0x6805, 0x6807, 0x680F, 0x6811,
	0x6813, 0x6837, 0x6839, 0x683C, 0x6846, 0x6848, 0x684C, 0x6863, 0x6866, 0x6876, 0x68AF, 0x68B0,
	0x68C0, 0x68D5, 0x6905, 0x690D, 0x697C, 0x6988, 0x6A21, 0x6A2A, 0x6A31, 0x6A59, 0x6A61, 0x6B21,
	0x6B63, 0x6B64, 0x6B65, 0x6B66, 0x6B7B, 0x6BB5, 0x6BCF, 0x6BEF, 0x6C34, 0x6C7D, 0x6C99, 0x6CA1,
	0x6CB9, 0x6CBF, 0x6CC9, 0x6CD5, 0x6CDB, 0x6CE2, 0x6CE5, 0x6CF3, 0x6D3B, 0x6D41, 0x6D45, 0x6D77,
	0x6D88, 0x6DE1, 0x6DF1, 0x6DF7, 0x6DFB, 0x6E05, 0x6E32, 0x6E38, 0x6E90, 0x6ED1, 0x6EDA, 0x6EE1,
	0x6EE4, 0x6F06, 0x6F14, 0x6F20, 0x6FC0, 0x7011, 0x704C, 0x706B, 0x706F, 0x7070, 0x7075, 0x70B8,
	0x70B9, 0x70DF, 0x7136, 0x7167, 0x7206, 0x7247, 0x7248, 0x724C, 0x7262, 0x7269, 0x72B6, 0x72D9,
	0x72EC, 0x72F1, 0x7387, 0x73A9, 0x73AB, 0x73B0, 0x73BB, 0x7403, 0x7406, 0x7470, 0x7483, 0x74E6,
	0x74F7, 0x751F, 0x7528, 0x7531, 0x7535, 0x7537, 0x753B, 0x7559, 0x7565, 0x767D, 0x767E, 0x7684,
	0x76AE, 0x76D1, 0x76D4, 0x76D6, 0x76D8, 0x76EE, 0x76F4, 0x76F8, 0x76FE, 0x770B, 0x771F, 0x7784,
	0x77F3, 0x7801, 0x7802, 0x7816, 0x7834, 0x786E, 0x788E, 0x78B0, 0x793A, 0x7981, 0x79BB, 0x79CB,
	0x79CD, 0x79D2, 0x79DF, 0x79F0, 0x79FB, 0x7A0D, 0x7A0E, 0x7A7A, 0x7A7F, 0x7A97, 0x7ACB, 0x7AD6,
	0x7AD9, 0x7AE0, 0x7AEF, 0x7AF9, 0x7B2C, 0x7B3C, 0x7B49, 0x7B51, 0x7B52, 0x7B80, 0x7B97, 0x7BB1,
	0x7BF1, 0x7C7B, 0x7C89, 0x7C97, 0x7C98, 0x7CBE, 0x7CFB, 0x7EA2, 0x7EA7, 0x7EB8, 0x7EB9, 0x7EBF,
	0x7EC3, 0x7EC4, 0x7EC6, 0x7EC8, 0x7ECF, 0x7ED1, 0x7ED3, 0x7ED8, 0x7EDC, 0x7EE3, 0x7EE7, 0x7EED,
	0x7EFF, 0x7F13, 0x7F16, 0x7F18, 0x7F29, 0x7F3A, 0x7F51, 0x7F5A, 0x7F6E, 0x7FFB, 0x8001, 0x8005,
	0x800C, 0x804A, 0x8054, 0x80CC, 0x80CE, 0x80F6, 0x80F8, 0x80FD, 0x811A, 0x8179, 0x817F, 0x81C2,
	0x81EA, 0x81F3, 0x81F4, 0x822A, 0x8272, 0x8282, 0x82A6, 0x82B1, 0x82C7, 0x82D4, 0x82F1, 0x8303,
	0x8349, 0x836F, 0x83C7, 0x83CA, 0x83DC, 0x8425, 0x8475, 0x84DD, 0x8513, 0x8568, 0x85B0, 0x85CF,
	0x85E4, 0x8611, 0x8679, 0x87BA, 0x884C, 0x8857, 0x8861, 0x8863, 0x8868, 0x888B, 0x88AB, 0x88C5,
	0x8981, 0x89C1, 0x89C2, 0x89C4, 0x89C6, 0x89C8, 0x89D2, 0x89E3, 0x89E6, 0x8A00, 0x8B66, 0x8BA1,
	0x8BA4, 0x8BA9, 0x8BAD, 0x8BAE, 0x8BB8, 0x8BBE, 0x8BBF, 0x8BD5, 0x8BDD, 0x8BE5, 0x8BED, 0x8BEF,
	0x8BF7, 0x8BFB, 0x8C03, 0x8D27, 0x8D28, 0x8D2D, 0x8D34, 0x8D39, 0x8D44, 0x8D70, 0x8D77, 0x8D85,
	0x8D8A, 0x8DB3, 0x8DC3, 0x8DD1, 0x8DDD, 0x8DDF, 0x8DEF, 0x8DF3, 0x8E22, 0x8E72, 0x8EAB, 0x8F66,
	0x8F6C, 0x8F6E, 0x8F74, 0x8F7D, 0x8F86, 0x8F91, 0x8F93, 0x8FA8, 0x8FB9, 0x8FBE, 0x8FC7, 0x8FD1,
	0x8FD4, 0x8FD8, 0x8FD9, 0x8FDB, 0x8FDC, 0x8FDE, 0x8FDF, 0x9000, 0x9001, 0x9002, 0x9009, 0x900F,
	0x9010, 0x9014, 0x901A, 0x901F, 0x9020, 0x9053, 0x906E, 0x907F, 0x90A3, 0x90C1, 0x90E8, 0x90FD,
	0x914D, 0x91CC, 0x91CD, 0x91CF, 0x91D1, 0x9488, 0x949F, 0x94A2, 0x94AE, 0x94B1, 0x94C1, 0x94F2,
	0x9500, 0x9501, 0x950B, 0x9519, 0x9525, 0x952E, 0x955C, 0x957F, 0x95E8, 0x95EA, 0x95ED, 0x95EE,
	0x95F4, 0x961F, 0x9632, 0x9634, 0x9635, 0x9640, 0x9650, 0x9662, 0x9664, 0x968F, 0x9690, 0x9699,
	0x96BE, 0x96C6, 0x96CF, 0x96EA, 0x96F7, 0x96FE, 0x9700, 0x9713, 0x9730, 0x9759, 0x975E, 0x9760,
	0x9762, 0x97F3, 0x9875, 0x9876, 0x9879, 0x9884, 0x9891, 0x9898, 0x989C, 0x98DE, 0x9970, 0x9999,
	0x9A6C, 0x9A8C, 0x9AD8, 0x9EA6, 0x9EC4, 0x9ED1, 0x9ED8, 0x9F20, 0x9F50, 0xFF01, 0xFF08, 0xFF09,
	0xFF0C, 0xFF0D, 0xFF1A, 0xFF1B, 0xFF1F, 0xFF5E,
};

#define PCZH_FONT "gfx/fonts/chinese.ttf"
#define PCLANG_COUNT( a ) ( sizeof( a ) / sizeof( a[0] ))

static bool s_bZhDictionary = false;

// Is this session in Chinese? Decided once: the menu fonts are made before
// config.cfg is executed, so config.cfg is read here when the cvar is not set yet.
bool PCLang_ZhSession( void )
{
	static int s_zh = -1;
	if( s_zh >= 0 )
		return s_zh != 0;

	s_zh = EngFuncs::GetCvarFloat( "ui_vietnamese" ) == 2.0f ? 1 : 0;
	if( !s_zh )
	{
		int len = 0;
		char *cfg = (char *)EngFuncs::COM_LoadFile( "config.cfg", &len );
		if( cfg )
		{
			const char *name = "ui_vietnamese";
			const size_t nl = strlen( name );
			for( int i = 0; i + (int)nl < len; i++ )
			{
				if(( i == 0 || cfg[i - 1] == '\n' ) && !strncmp( cfg + i, name, nl ) && ( cfg[i + nl] == ' ' || cfg[i + nl] == '\t' ))
				{
					const char *p = cfg + i + nl;
					while( p < cfg + len && ( *p == ' ' || *p == '\t' || *p == '"' )) p++;
					if( p < cfg + len && atoi( p ) == 2 )
						s_zh = 1;
					break;
				}
			}
			EngFuncs::COM_FreeFile( cfg );
		}
	}
	return s_zh != 0;
}

// font file for every menu font while the menu is in Chinese (NULL = normal fonts)
const char *PCLang_ZhFontFile( void )
{
	static int s_have = -1;
	if( !PCLang_ZhSession( ))
		return NULL;
	if( s_have < 0 )
	{
		s_have = EngFuncs::FileExists( PCZH_FONT, false ) ? 1 : 0;
		if( !s_have )
			Con_Printf( "^1Chinese menu: " PCZH_FONT " not found, Chinese letters will be empty\n" );
	}
	return s_have ? PCZH_FONT : NULL;
}

// Chinese letters for the font textures (NULL when the menu is not in Chinese)
const uint32_t *PCLang_ZhChars( size_t *count )
{
	if( !PCLang_ZhSession( ))
	{
		*count = 0;
		return NULL;
	}
	*count = PCLANG_COUNT( s_pcZhChars );
	return s_pcZhChars;
}

// the Chinese strings are in the dictionary and the fonts have the letters
bool PCLang_ZhActive( void )
{
	return s_bZhDictionary && PCLang_ZhSession();
}

// Chinese text of an English text of the Advanced Settings window (or the English text)
const char *PCLang_ZhText( const char *en )
{
	if( !en || !en[0] )
		return en;
	for( size_t i = 0; i < PCLANG_COUNT( s_pcLangZhAdv ); i++ )
		if( !strcmp( s_pcLangZhAdv[i].key, en ))
			return s_pcLangZhAdv[i].vi;
	for( size_t i = 0; i < PCLANG_COUNT( s_pcLangZh ); i++ )
		if( !strcmp( s_pcLangZh[i].key, en ))
			return s_pcLangZh[i].vi;
	return en;
}

void PCLang_InsertBuiltin( void (*insert)( const char *key, const char *value ))
{
	if( EngFuncs::GetCvarFloat( "ui_vietnamese" ) == 2.0f )
	{
		for( size_t i = 0; i < PCLANG_COUNT( s_pcLangZh ); i++ )
			insert( s_pcLangZh[i].key, s_pcLangZh[i].vi );
		s_bZhDictionary = true;
		return;
	}

	for( size_t i = 0; i < PCLANG_COUNT( s_pcLangVi ); i++ )
		insert( s_pcLangVi[i].key, s_pcLangVi[i].vi );
}
