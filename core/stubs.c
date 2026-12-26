/* stubs.c -- parts of 86Box that PiDOS leaves out (network, printers,
   archives, 8086 microcode). No headers here: only the names matter. */
#define NONE(f) void *f(void) { return 0; }
NONE(network_init) NONE(network_reset) NONE(network_close) NONE(network_attach) NONE(network_attach_modem)
NONE(network_tx) NONE(network_connect) NONE(network_is_connected) NONE(network_dev_available)
NONE(network_dev_to_id) NONE(network_available) NONE(netcard_close)
NONE(network_card_get_from_internal_name) NONE(network_card_get_from_old_internal_name)
NONE(network_card_getdevice) NONE(network_card_available)
const char *network_card_get_internal_name(int c) { (void) c; return "none"; }
int            network_ndev;
unsigned short net_card_current;
char           net_cards_conf[8192] __attribute__((aligned(16)));

NONE(media_archive_open) NONE(media_archive_close) NONE(media_archive_root) NONE(media_archive_extract)
NONE(media_archive_unreadable) NONE(media_archive_is_archive) NONE(media_temp_file)
NONE(media_temp_file_set_size)
int media_codepage(void) { return 437; }
NONE(chd_image_open) NONE(cdrom_image_is_chd)
NONE(local_getline)

NONE(xtce_core_create) NONE(xtce_core_set_nmi) NONE(xtce_core_run_instruction) NONE(xtce_core_nmi_sampling)
NONE(xtce_core_nmi_pending) NONE(xtce_core_load_regs) NONE(xtce_core_get_regs)

NONE(dp8390_chipmem_write) NONE(dp8390_chipmem_read) NONE(dp8390_write_cr) NONE(dp8390_read_cr)
NONE(dp8390_soft_reset) NONE(dp8390_set_defaults) NONE(dp8390_rx) NONE(dp8390_reset) NONE(dp8390_mem_alloc)
NONE(dp8390_page0_read) NONE(dp8390_page0_write) NONE(dp8390_page1_read) NONE(dp8390_page1_write)
NONE(dp8390_page2_read) NONE(dp8390_page2_write)

/* devices that can not be chosen */
#define DEVICE(d) const void *const d[16] = { "not available", "none" };
DEVICE(dp8390_device) DEVICE(plip_device) DEVICE(threec589d_device)
DEVICE(lpt_prt_text_device) DEVICE(lpt_prt_ps_device) DEVICE(lpt_prt_pr201_device)
DEVICE(lpt_prt_pcl_device) DEVICE(lpt_prt_escp_device) DEVICE(char_serial_passthrough_com_device)
DEVICE(bt848_device) DEVICE(bt848a_device) DEVICE(bt849a_device) DEVICE(cx878a_device)
DEVICE(powervr_pcx_device) DEVICE(unittester_device) DEVICE(pc9821a_e11_device)
NONE(rivatimer_init) NONE(rivatimer_update_all) NONE(media_archive_read) NONE(media_archive_extract_all)
NONE(joystick_init) NONE(joystick_process) NONE(joystick_close)
DEVICE(rtl8139c_plus_onboard_device) DEVICE(threec905_onboard_device) DEVICE(threec509b_onboard_device)
DEVICE(pcnet_am79c973_onboard_device) DEVICE(pcnet_am79c970a_onboard_device) DEVICE(i82559er_onboard_device)
DEVICE(i82559c_onboard_device) DEVICE(i82557b_onboard_device) DEVICE(dp83815_onboard_device)
DEVICE(i82558b_onboard_device) DEVICE(threec905b_onboard_device) DEVICE(lance_vaxmate_device)
