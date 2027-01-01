/* stubs.c -- parts of 86Box that PiDOS leaves out (printers,
   archives, 8086 microcode). No headers here: only the names matter. */
#define NONE(f) void *f(void) { return 0; }

NONE(media_archive_open) NONE(media_archive_close) NONE(media_archive_root) NONE(media_archive_extract)
NONE(media_archive_unreadable) NONE(media_archive_is_archive) NONE(media_temp_file)
NONE(media_temp_file_set_size)
int media_codepage(void) { return 437; }
NONE(chd_image_open) NONE(cdrom_image_is_chd)
NONE(local_getline)

NONE(xtce_core_create) NONE(xtce_core_set_nmi) NONE(xtce_core_run_instruction) NONE(xtce_core_nmi_sampling)
NONE(xtce_core_nmi_pending) NONE(xtce_core_load_regs) NONE(xtce_core_get_regs)

/* devices that can not be chosen */
#define DEVICE(d) const void *const d[16] = { "not available", "none" };
DEVICE(plip_device)
DEVICE(lpt_prt_text_device) DEVICE(lpt_prt_ps_device) DEVICE(lpt_prt_pr201_device)
DEVICE(lpt_prt_pcl_device) DEVICE(lpt_prt_escp_device) DEVICE(char_serial_passthrough_com_device)
DEVICE(bt848_device) DEVICE(bt848a_device) DEVICE(bt849a_device) DEVICE(cx878a_device)
DEVICE(powervr_pcx_device) DEVICE(unittester_device) DEVICE(pc9821a_e11_device)
NONE(rivatimer_init) NONE(rivatimer_update_all) NONE(media_archive_read) NONE(media_archive_extract_all)
NONE(joystick_init) NONE(joystick_process) NONE(joystick_close)
NONE(pccard_mfc_irq)
