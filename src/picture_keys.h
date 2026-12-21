// Picture IDs for GTA VI 1.0.2.1, checked against data/ttdb/ui/ttdb_ui.ttpf. By afkarxyz (pull request #151), taken
// as the pull request has it in 0.14.2 (animals, weapons, items, props; its extra_picture_keys.h is not in yet). The
// tables were made by the author from the game's files; there is no generator in tools/re yet (tools/re/README.md).
// The row key is the model hash (animals/props) or catalog item ID (weapons/items).
// The second key is the texture in the UI store. Only the keys are shipped.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace picture_keys {
struct Binding { uint64_t row, texture; };

template<size_t N>
inline uint64_t lookup(const Binding (&rows)[N], uint64_t id) {
    const auto it = std::lower_bound(rows, rows + N, id, [](const Binding& b, uint64_t key) { return b.row < key; });
    return it != rows + N && it->row == id ? it->texture : 0;
}

// peds.txt model -> GRID_SML_L_ANML_<suffix>. The game shares species art
// across some sexes, coats and numbered variants. No human ped fallback.
inline constexpr Binding animals[] = {
    {0x006B6DFC5EEB3E19ull, 0x318DE0C9E3C9E474ull},  // crm_rabbit_marsh_m_00 -> rabbit_marsh
    {0x00A7CA802D95CF65ull, 0x735B85388D008E37ull},  // crf_tarpon_atlantic_m_00 -> tarpon_atlantic
    {0x00DA84A590E30D7Cull, 0x9639C7B543B39556ull},  // crm_goat_alpine_m_00 -> goat_alpine
    {0x03609D1A43FB5AA9ull, 0xE5CE4C29E5509110ull},  // crm_panther_florida_f_00 -> panther_florida
    {0x03BB33360683F90Bull, 0x42C4443A1D8B5BC5ull},  // crb_eagle_golden_m_00 -> eagle_golden
    {0x04018E13211264C8ull, 0x8C5EB86D8CD684B8ull},  // crf_sailfish_atlantic_m_00 -> sailfish_atlantic
    {0x04739EA95782A9C9ull, 0x203501D7857DBD8Aull},  // crf_pickeral_redfin_m_00 -> pickeral_redfin
    {0x06AE53F9F9416B58ull, 0x378F47E117DCEF53ull},  // crb_owl_barnamerican_m_00 -> owl_americanbarn
    {0x070D9F2B5087B7DDull, 0x37131DEE3C84E127ull},  // crm_whale_humpback_m_02 -> whale_humpback
    {0x0972600D7E9EA1ECull, 0x363056EE35D7632Bull},  // crb_killdeer_generic_m_00 -> killdeer_generic
    {0x09DF2A8FEA549FC7ull, 0xA5E232014835646Dull},  // crr_monitor_nile_m_00 -> monitor_nile
    {0x0A7F85B3E3323FAEull, 0x6588F5D827D0E690ull},  // crb_woodpecker_redbellied_m_00 -> woodpecker_redbellied
    {0x0A96439A006436D6ull, 0x534D269CC6E2AC40ull},  // crm_bear_legendary_m_00 -> legendary_bear
    {0x0B135E2D42816BCBull, 0xF7B03FC7A24BAB99ull},  // crf_fish_sugar_m_00 -> sugarfish
    {0x0C5D1D77DB4D674Bull, 0xA67E9362D8926610ull},  // crm_opossum_virginia_f_00 -> opossum_virginia
    {0x0C667DA1D98DF38Full, 0xDAEBFEF9A7B5C575ull},  // crb_oriole_breastedspot_m_00 -> oriole_spotbreasted
    {0x0CC7B05FA9DF60DFull, 0x3FA5F6AF9677B313ull},  // crm_dog_terrieryorkshirestray_m_00 -> dog_yorkshireterrier
    {0x0D218D6D1BC9A48Eull, 0xF4FD18229878EF7Eull},  // crm_dog_pinscherdoberman_f_00 -> dog_dobermanpinscher
    {0x0EC43010C3A27EEDull, 0x819D65371B36F6F7ull},  // crm_chimpanzee_m_00 -> chimpanzee
    {0x11407CE84A6C4684ull, 0x36FC7BCDB32FB219ull},  // crm_rabbit_cottontaileastern_m_00 -> rabbit_cottontail_eastern
    {0x124BF883A1E481BBull, 0x8CE54061A7867812ull},  // crm_fox_redamerican_m_00 -> fox_red
    {0x13ABF047DDA07FBDull, 0x815B5F6EE86A7FE6ull},  // crb_duck_mottled_m_00 -> duck_mottled
    {0x147405EB1BD01145ull, 0x02F546A88E549D2Full},  // crb_sanderling_generic_m_00 -> sanderling
    {0x14DD6EE78894DBEDull, 0x2F8884593BA97DFAull},  // crf_cobia_generic_m_00 -> cobia_generic
    {0x150551C453EA7AF1ull, 0x7A95700FDC1DE5D4ull},  // crf_snapper_rednorthern_m_00 -> snapper_northern_red
    {0x15E27C8DD4E7B55Bull, 0x0C2D8E21F9A3E500ull},  // crr_crocodile_legendary_m_00 -> legendary_crocodile
    {0x16D9C21E0562FBFBull, 0x4D0D34CE094ED74Full},  // crf_stingray_atlantic_m_00 -> stingray_atlantic
    {0x16F688DD327AB1AFull, 0x9F7B0B67AE7A5D5Eull},  // crf_snapper_yellowtail_m_00 -> snapper_yellowtail
    {0x19C29F14560B5178ull, 0x4E0F0DB3D9417FA1ull},  // crb_goose_canada_m_00 -> goose_canada
    {0x1B4E9270B06A2E6Bull, 0x9EC9CB23B95F3BFDull},  // crf_porgy_littlehead_f_00 -> porgy_littlehead
    {0x1B875A15A0B28457ull, 0xF7D527F94F997629ull},  // crb_hawk_shoulderedred_m_00 -> hawk_redshouldered
    {0x1BBCE74E70DFE583ull, 0xA9A9E1A7BB294E07ull},  // crm_pig_yorkshireamerican_m_00 -> pig
    {0x1C0F8062993A5CE7ull, 0x71CF2787753EE9B1ull},  // crb_osprey_western_m_00 -> osprey_western
    {0x1CFE14F55D98CE23ull, 0x082378D2814E9BA1ull},  // crm_dog_shepherdgerman_m_00 -> dog_germanshepherd
    {0x1D114E22446C969Dull, 0x8D875B420A3E4ED1ull},  // cra_toad_cane_m_00 -> toad_cane
    {0x1EB9238F686A8FFCull, 0xD81F87D8B25ADE67ull},  // crb_crow_american_m_00 -> crow_american
    {0x1F1EF3358EC2F4BCull, 0x68BA50276D908431ull},  // crm_whale_orca_m_01 -> orca
    {0x1FC105F712AC5FFEull, 0x550EFF98F9CC4830ull},  // crm_dog_chihuahua_f_00 -> dog_chihuahua
    {0x20637CADD3E166C4ull, 0xBD357B5E6FC1B25Dull},  // crb_anhinga_anhinga_m_00 -> anhinga
    {0x20A01E0A3DFB74DFull, 0x72B76887E32D6980ull},  // crf_grunt_bluestriped_m_00 -> grunt_bluestriped
    {0x2110B54523C9864Cull, 0x9AB59EC5A57D0C2Full},  // crm_boar_rarespotted_m_00 -> boar_spotted_wild
    {0x21C22A21438D2714ull, 0x597D117E1D7EA575ull},  // crm_dog_terrierbullpitamerican_f_00 -> dog_americanpitbullterrier
    {0x238089A714D7AC04ull, 0x1A2A388CD64F1ABAull},  // cra_frog_leopardsouthern_m_00 -> frog_southernleopard
    {0x23FB60934E938F92ull, 0x9BAACD39A8EF83F7ull},  // crb_crane_whooping_m_00 -> crane_whooping
    {0x261B04D6FAF12141ull, 0x33A843641CE056B2ull},  // crr_crocodile_mutated_m_00 -> crocodile_mutated
    {0x26417F50D0746FE7ull, 0xE5CE4C29E5509110ull},  // crm_panther_florida_m_00 -> panther_florida
    {0x2804EC5DF4CCB358ull, 0x08207BF283B10ECDull},  // crb_gull_laughing_m_00 -> gull_laughing
    {0x28AA5A0B4023564Aull, 0xAE3CE729414385AAull},  // crm_dog_maltese_f_00 -> dog_maltese
    {0x2921491F2AC19A7Bull, 0x50058122066B912Bull},  // crb_hawk_tailedredeastern_m_00 -> hawk_redtailed
    {0x2B36F9213FE774F5ull, 0xEADC9FE868EE2F07ull},  // crm_macaque_rhesus_m_00 -> macaque_rhesus
    {0x2B85548FF876EBACull, 0x11910A4093311AD3ull},  // crr_snake_coraleastern_m_00 -> snake_coral_eastern
    {0x2BAC3FDB15AB81A9ull, 0x75AB1F83B6E48D6Full},  // crr_alligator_american_m_01 -> alligator_american
    {0x2DA2039A58ECB543ull, 0xFBA694A08806FC8Bull},  // crb_dodo_generic_f_02 -> dodo
    {0x2F357042A15FAD2Dull, 0x454D04B68876E9C7ull},  // crb_tern_caspian_m_00 -> tern_caspian
    {0x2FF03F5EA4157F80ull, 0xF277A1683ED63430ull},  // crr_turtle_snappingflorida_m_00 -> turtle_snapping_common
    {0x2FFE1F58C74E6F91ull, 0xD7CFBD1516AE06EEull},  // crm_bear_polar_f_00 -> polarbear
    {0x3043EB5B92788CE1ull, 0xC48F51764C87ACB1ull},  // crm_mouse_house_m_00 -> mouse
    {0x30DC2BA6D8C7D817ull, 0xD26EF43F1970D258ull},  // crb_eagle_bald_m_01 -> eagle_bald
    {0x31A72D634EE06CFCull, 0x9DCD329BDD9A9268ull},  // crf_bass_striped_m_00 -> bass_striped
    {0x3221ACA0CDC1F58Dull, 0x0ABA2FD874294B64ull},  // crm_horse_generic_m_00 -> horse_generic
    {0x32AB66A590F10B28ull, 0x68BA50276D908431ull},  // crm_whale_orca_m_00 -> orca
    {0x3483B991545EB8C3ull, 0x7F81E4F146850DC0ull},  // crf_eel_moraygreen_m_00 -> eel_moray_green
    {0x368842D42E48262Full, 0x77B93A1F564EE317ull},  // cra_toad_southern_m_00 -> toad_southern
    {0x36AFAD903A6373FBull, 0x278452594EC5407Aull},  // crb_gull_mutated_m_00 -> seagull_mutated
    {0x37DCBB4393B34BD3ull, 0x879AFDEC907A158Bull},  // crm_deer_legendary_m_00 -> legendary_deer
    {0x3851359D5123190Cull, 0x201772846BB659C8ull},  // crb_chicken_leghorn_m_00 -> chicken_leghorn
    {0x3899C402EF91761Full, 0x12CC3425F1570BEFull},  // crr_snake_corn_m_00 -> snake_corn
    {0x389F3B73FB0A0D87ull, 0xB74BDF2AB0D9265Eull},  // crb_chicken_cubalaya_f_00 -> chicken_cubalaya
    {0x394D5729078711DBull, 0x4017766D2DDF1CF9ull},  // crf_bass_searock_m_00 -> bass_rock_sea
    {0x397755239C9BED8Eull, 0xBB1B6B66AE8CCD23ull},  // crr_turtle_boxflorida_m_00 -> turtle_box_florida
    {0x3B07B997653A57C7ull, 0x87539E387DED9D20ull},  // crr_alligator_legendary_m_00 -> legendary_alligator
    {0x3B7318464FD78059ull, 0x62FFCF43D1FC755Bull},  // crm_dog_rottweiler_f_00 -> dog_rottweiler
    {0x3C01CDE11F3550CEull, 0x85A82D4B924900C0ull},  // crf_shark_blacktip_m_00 -> shark_blacktip
    {0x3CB90BFC619E954Aull, 0x3FDF37BF7A8CF894ull},  // crc_crab_landblue_m_00 -> crab_blueland
    {0x3CD15BC7AE86F886ull, 0x62FFCF43D1FC755Bull},  // crm_dog_rottweiler_m_00 -> dog_rottweiler
    {0x3F6AC9CC05284F83ull, 0xD34E92C51B822C62ull},  // crm_dog_collieborderstray_m_00 -> dog_bordercollie
    {0x3FEAC7E484A76A55ull, 0x60B6536F82CDD140ull},  // crm_cattle_holstein_m_00 -> cattle_holstein_male
    {0x4014084A72F4F532ull, 0x779CC483C81F5704ull},  // crf_shark_nurse_m_00 -> shark_nurse
    {0x417BD40508A721A1ull, 0xD26EF43F1970D258ull},  // crb_eagle_bald_m_00 -> eagle_bald
    {0x41DB242711A2662Cull, 0x13C3ACD6E2A5190Eull},  // crm_manatee_florida_m_00 -> manatee_florida
    {0x428AC324A19BFBBAull, 0xB9A83E570AEA16F5ull},  // crb_owl_hornedgreateastern_m_00 -> owl_easterngreathorned
    {0x43593B465A4CAEE5ull, 0x9DFE6698319E9CCEull},  // crf_lionfish_red_m_00 -> lionfish_red
    {0x440C3D008AEB6DAFull, 0xD26EF43F1970D258ull},  // crb_eagle_bald_m_02 -> eagle_bald
    {0x44C11C94F8351E3Full, 0x225DA34C5522FD56ull},  // crf_ray_mantaoceanicgiant_m_00 -> ray_giantoceanicmanta
    {0x45B215F3E2E37C29ull, 0x5D2806D6553CE57Bull},  // crm_fox_legendary_m_00 -> legendary_fox
    {0x46BD640CDD63D62Dull, 0xA290FF4B907490B7ull},  // crb_woodpecker_cockadedred_m_00 -> woodpecker_redcockaded
    {0x47848F158B3BCBB2ull, 0x2E1021A773B11EB0ull},  // crb_falcon_peregrineamerican_m_00 -> falcon_americanperegrine
    {0x4AA229ACA02A13CBull, 0xF4002799CFAC9E68ull},  // crb_robin_american_m_00 -> robin_american
    {0x4B600D7CC43F914Bull, 0x9EC9CB23B95F3BFDull},  // crf_porgy_littlehead_m_00 -> porgy_littlehead
    {0x4CEF56F74A60D46Aull, 0x550EFF98F9CC4830ull},  // crm_dog_chihuahua_m_00 -> dog_chihuahua
    {0x4E7DBE50742DC605ull, 0x6F0816A905B22D1Bull},  // crm_fox_raregolden_m_00 -> fox_golden
    {0x4F1EA219DAA1FD01ull, 0x4A594A7A0D9D03C3ull},  // crr_crocodile_american_m_00 -> crocodile_american
    {0x4FE7CCDEF490A242ull, 0xD34E92C51B822C62ull},  // crm_dog_collieborder_f_00 -> dog_bordercollie
    {0x502A0DAC6F986643ull, 0xB74BDF2AB0D9265Eull},  // crb_chicken_cubalaya_m_00 -> chicken_cubalaya
    {0x50781DF9655BC276ull, 0x24B41D559270E972ull},  // crb_finch_goldamerican_m_00 -> finch_american_gold
    {0x524F727E17D9E3DAull, 0x3A08F546599B66B4ull},  // crm_dog_bulldogfrench_f_00 -> dog_frenchbulldog
    {0x530119CE2C8C2C7Bull, 0x8670317BEEFCFD63ull},  // crm_dog_foxhoundamerican_f_00 -> dog_americanfoxhound
    {0x5346443AEC578397ull, 0xA5EDEC9EDF9324A3ull},  // crb_peafowl_indian_m_00 (Indian Peafowl, visually verified)
    {0x540996C4036DDA07ull, 0xCCD89330A1049C0Eull},  // crm_fox_gray_m_00 -> fox_gray
    {0x55583DCC6F7F4F4Dull, 0xAEB8818FEEF7DE99ull},  // crf_parrotfish_stoplight_m_00 -> parrotfish_stoplight
    {0x567E5686EE64E605ull, 0x83C5BFF689A3BD1Bull},  // crm_dog_carolinastray_m_00 -> dog_carolina
    {0x5768F373FBEB1D09ull, 0x4D1D7B927E2055F1ull},  // crf_jack_ambergreater_m_00 -> amberjack
    {0x590C4FEC573771A1ull, 0x75BD626C5D35030Aull},  // crf_drum_black_m_00 -> drum_black
    {0x59ABAFB7C55375A6ull, 0x009B74457D09F689ull},  // crr_iguana_rarered_m_00 -> iguana_super_red
    {0x5A35DA930DAC25E3ull, 0x4C7225A76014A405ull},  // crb_vulture_black_m_00 -> vulture_black
    {0x5B60C3986164BFBBull, 0xDD28B675F0E843E4ull},  // crr_turtle_softshellflorida_m_00 -> turtle_softshell_florida
    {0x5BA85D8A8C5DF8FFull, 0xB3E88A4886494107ull},  // crf_grouper_goliathatlantic_m_00 -> grouper_atlanticgoliath
    {0x5BDB951FD578A409ull, 0x4DE9C90D144307F5ull},  // crm_coyote_legendary_m_00 -> legendary_coyote
    {0x60484B4C8192A3B9ull, 0xA5B01412F7FE4C8Dull},  // crf_tuna_bluefinatlantic_m_00 -> tuna_atlanticbluefin
    {0x60B6B703517AE350ull, 0x6397F13CD65FA1D4ull},  // crr_caiman_spectacled_m_00 -> caiman_spectacled
    {0x617DEE7EADF9B4E4ull, 0x714E87FA0D797739ull},  // crf_shark_hammerheadgreat_m_00 -> shark_hammerhead
    {0x6380BA3264E90DFFull, 0x0F8F1F36C1004E49ull},  // crb_finch_house_m_00 -> finch_house
    {0x63CD79FA8E9A2350ull, 0xE8182C2944249F5Dull},  // crm_boar_wild_m_00 -> boar_wild
    {0x654A68ABE90DC342ull, 0x41D1F61964223000ull},  // crb_heron_tricolored_m_00 -> heron_tricolored
    {0x66AF9CE05E7DB99Cull, 0x29713483BBD43641ull},  // crb_egret_great_m_00 -> egret_great
    {0x69013EA33CA9D767ull, 0x1631763A37C35638ull},  // crf_ray_eaglespotted_m_00 -> ray_spottedeagle
    {0x696AD784718503C1ull, 0x5107024122DF4EC2ull},  // crm_dog_boxer_f_00 -> dog_boxer
    {0x698E5BAC8D94EA77ull, 0x1D0788A571AA4F60ull},  // crb_parakeet_monk_m_00 -> parakeet_monk
    {0x69B3CE595C36A94Full, 0x28A027DFCA3E431Full},  // crm_dog_catahoulacur_f_00 -> dog_catahoulacur
    {0x6BF3296CA050F086ull, 0x4075DBACF43718D1ull},  // crf_grouper_black_m_00 -> grouper_black
    {0x6C1530B04FACC889ull, 0xB4CB06A3A3688706ull},  // crr_iguana_green_m_01 -> iguana_green
    {0x6DE86F7C80E4767Bull, 0xB4CB06A3A3688706ull},  // crr_iguana_green_m_02 -> iguana_green
    {0x6F4CD19325065B7Full, 0x86A78170BBC2A8B9ull},  // crf_jellyfish_manowar_m_00 -> jellyfish_manowar
    {0x72FA12A8666EFEF6ull, 0xF4FD18229878EF7Eull},  // crm_dog_pinscherdoberman_m_00 -> dog_dobermanpinscher
    {0x7443A70527844EB4ull, 0x4148D2B62A91527Bull},  // crf_dolphinfish_common_m_00 -> mahimahi
    {0x7527005B005C813Eull, 0xA7CD5DD766E7879Dull},  // crm_deer_whitetailed_m_00 -> deer_whitetailed_male
    {0x756FFE347C563523ull, 0xD3298D9147695B2Dull},  // crb_jay_blueflorida_m_00 -> jay_floridablue
    {0x757D29DD008C9A10ull, 0x28A027DFCA3E431Full},  // crm_dog_catahoulacur_m_00 -> dog_catahoulacur
    {0x763AEC56FEF02612ull, 0x2B1EB25257604BEBull},  // crf_bass_largemouth_m_00 -> bass_largemouth
    {0x77DC3510037DCE9Bull, 0x4405B789EFF97A49ull},  // crm_bear_blackamerican_m_00 -> bear_americanblack
    {0x785067786233950Aull, 0x03621E158182DCBFull},  // crm_squirrel_grayeastern_m_00 -> squirrel_gray
    {0x7921A5A962E0157Aull, 0x5BDAA566FB4D455Bull},  // crm_bobcat_rareblack_m_00 -> bobcat_black
    {0x794B7CF4C221BC3Cull, 0xF0C83407E656103Aull},  // crb_gannet_northern_m_00 -> gannet_northern
    {0x79B88D477D9BB0D3ull, 0x290EBD64EA6045A0ull},  // crb_cardinal_northern_m_00 -> cardinal_northern
    {0x7A838884E2AD865Cull, 0x761E2E890B1A816Aull},  // crm_boar_legendary_m_00 -> legendary_boar
    {0x7B17DF6E9F694C8Full, 0xFBDAFBC833ED0A73ull},  // crm_dog_shepherdaustralian_m_00 -> dog_australianshepherd
    {0x7D7C7A5D05A3AF5Cull, 0x6EEB68AD9FBB77D1ull},  // crm_sheep_coastgulf_m_00 -> sheep_gulfcoast
    {0x7DB8AF74BA896E37ull, 0x5DD9D33A853701A8ull},  // crf_catfish_channel_m_00 -> catfish_channel
    {0x7EB1764F767D6DB6ull, 0xE110E139FA3ACDB1ull},  // crf_carp_koi_m_00 -> koi
    {0x7EFE132328B8A025ull, 0xA1052D8F53F7CDDFull},  // crf_bluegill_generic_m_00 -> bluegill_generic
    {0x7F0C451F063187D9ull, 0x714CC4EE29AD1A5Full},  // crm_nutria_m_00 -> nutria
    {0x7F9C9A53448B095Eull, 0xE60CAA13FD1BEC2Dull},  // crf_barracuda_great_m_00 -> barracuda_great
    {0x7FAA4948BF9821A5ull, 0xC0B74EF452067656ull},  // crb_mockingbird_northern_m_00 -> mockingbird_northern
    {0x80CA317ECF58197Aull, 0xA74BAC7EF4B49A90ull},  // crr_snake_pythonburmese_m_01 -> snake_python_burmese
    {0x80EEF5A7F4B0D9A7ull, 0xF6C2B6B0A4D509C2ull},  // crr_turtle_seagreen_m_00 -> turtle_greensea
    {0x813496669306689Dull, 0x819D65371B36F6F7ull},  // crm_chimpanzee_western_m_00 -> chimpanzee
    {0x849096680F879F41ull, 0x9DF56BCB1EAF2AFEull},  // crf_shark_bull_m_00 -> shark_bull
    {0x86D61B446B73A0F8ull, 0x47C16B4AB758F6FDull},  // crb_parrot_amazonredcrowned_m_00 -> parrot_redcrowned
    {0x86F582C846A9860Eull, 0x0A0B41C5ECC49B34ull},  // crm_dog_poodlestandard_m_00 -> dog_standardpoodle
    {0x872D5C206126BD0Dull, 0x37131DEE3C84E127ull},  // crm_whale_humpback_m_01 -> whale_humpback
    {0x886820B8B82C3E9Eull, 0x4A594A7A0D9D03C3ull},  // crr_crocodile_american_m_02 -> crocodile_american
    {0x89123293AF13E8B0ull, 0x179FDB2C651C1EBFull},  // crr_snake_kingflorida_m_00 -> snake_king_florida
    {0x8948195E4814E12Eull, 0x3FA5F6AF9677B313ull},  // crm_dog_terrieryorkshire_f_00 -> dog_yorkshireterrier
    {0x8B19306E7F81E808ull, 0x51703041CC645881ull},  // crf_snook_common_m_00 -> snook_common
    {0x8C685EA75A1C78D2ull, 0xA67E9362D8926610ull},  // crm_opossum_virginia_m_00 -> opossum_virginia
    {0x8CC3B15E89B87F37ull, 0x8EE1FB9FF2BABE87ull},  // crm_bat_brownbig_m_00 -> bat_bigbrown
    {0x8D8BB9C60CC63D76ull, 0xB966127F73D26A80ull},  // crf_permit_generic_m_00 -> permit_generic
    {0x8E247A08E7E47EFCull, 0xE63551A7AD8E4862ull},  // crb_cockatoo_crestedyellow_m_00 -> cockatoo_yellowcrested
    {0x8EBF18A914C983AFull, 0x1704CC0A437D4CD1ull},  // cra_frog_treegreenamerican_m_00 -> frog_americangreentree
    {0x8F3CE1C977482FDAull, 0x0546223253AAC21Aull},  // crr_iguana_rareblue_m_00 -> iguana_axanthic_blue
    {0x90672F82474E460Full, 0x199B366E84613840ull},  // crm_dog_retrieverlabrador_m_00 -> dog_labradorretriever
    {0x9358E3A84ADD3C63ull, 0x730AA1768CA60897ull},  // crm_dog_malinoisbelgian_m_00 -> dog_belgianmalinois
    {0x93E7B25792C942F7ull, 0x597D117E1D7EA575ull},  // crm_dog_terrierbullpitamerican_m_00 -> dog_americanpitbullterrier
    {0x94C42965DC9945D4ull, 0x22FCBCF6F2B60741ull},  // crb_loon_common_m_00 -> loon_common
    {0x96C46FF5B2DF4D34ull, 0x8B32D8A9E0C762B8ull},  // crm_muskrat_roundtailed_m_00 -> muskrat_roundtailed
    {0x984A14C449F3CDB2ull, 0xC992D95C5264F482ull},  // crb_sparrow_house_m_00 -> sparrow_house
    {0x9957513219147E9Cull, 0x5107024122DF4EC2ull},  // crm_dog_boxerstray_m_00 -> dog_boxer
    {0x9C2151090FF80B2Aull, 0xC9BC33657810158Bull},  // crf_fish_salt_m_00 -> salt_fish
    {0x9F0F8BC9AA7474B5ull, 0xBA753EF57A90D98Aull},  // crm_cat_feral_m_00 -> cat_feral
    {0x9F7EE14A86CE7875ull, 0x819D65371B36F6F7ull},  // crm_chimpanzee_western_m_02 -> chimpanzee
    {0xA069DB761A405E2Full, 0x42D932686AF2BBD1ull},  // crb_jay_scrubflorida_m_00 -> jay_scrub
    {0xA09E694941B76EC4ull, 0x0A0B41C5ECC49B34ull},  // crm_dog_poodlestandard_f_00 -> dog_standardpoodle
    {0xA10C2CC40A899475ull, 0xD7CFBD1516AE06EEull},  // crm_bear_polar_m_00 -> polarbear
    {0xA13F54B1AF590A18ull, 0x5D58D8AF2D60591Full},  // crb_turkey_wildflorida_m_00 -> turkey_wild
    {0xA4042CEBCB47589Eull, 0x082378D2814E9BA1ull},  // crm_dog_shepherdgermanstray_m_00 -> dog_germanshepherd
    {0xA4BC403328D25299ull, 0x3FA5F6AF9677B313ull},  // crm_dog_terrieryorkshire_m_00 -> dog_yorkshireterrier
    {0xA6DA38950FE0CD06ull, 0xB0D1001B00DECBEDull},  // crf_eel_american_m_00 -> eel_american
    {0xA7CF530F0F0C474Full, 0x59EB46E296402E35ull},  // crf_sunfish_redbreast_m_00 -> sunfish_redbreast
    {0xA81503572F836490ull, 0x294EE11EF7CB58B1ull},  // crf_swordfish_atlanticnorth_m_00 -> north_atlantic_swordfish
    {0xA89CE0D2D897711Aull, 0xF203676DD8DEA132ull},  // crb_gallinule_purpleamerican_m_00 -> gallinule_americanpurple
    {0xA90728165725A86Dull, 0x28A027DFCA3E431Full},  // crm_dog_catahoulacurstray_m_00 -> dog_catahoulacur
    {0xA935F87073B6349Bull, 0x6EEB68AD9FBB77D1ull},  // crm_sheep_coastgulf_f_00 -> sheep_gulfcoast
    {0xAB0489377890EA63ull, 0x118C82D44F3110B2ull},  // crm_dolphin_bottlenosecommon_m_00 -> dolphin_bottlenose
    {0xAC1AD04D7334E54Bull, 0xB9016CC3FA443468ull},  // crf_jellyfish_moon_m_00 -> jellyfish_moon
    {0xAC8542F2AC438A96ull, 0x199B366E84613840ull},  // crm_dog_retrieverlabradorstray_f_00 -> dog_labradorretriever
    {0xAF03E34B3CAEFB2Aull, 0xC4C45713E61E096Eull},  // crm_rat_brown_m_00 -> rat_brown
    {0xB232025905F80B59ull, 0x56E3E35F4FA031A8ull},  // crm_dolphin_shortbeakedcommon_m_00 -> dolphin_shortbeakedcommon
    {0xB2C77AE94D15791Cull, 0x317CFFE67595FA60ull},  // crm_armadillo_ninebanded_m_00 -> armadillo_ninebanded
    {0xB63445F9AC41BF1Aull, 0xFBA694A08806FC8Bull},  // crb_dodo_generic_f_00 -> dodo
    {0xB6A3DAC55A48CBAFull, 0xDEE8FEB1E3320D43ull},  // crf_grouper_tiger_m_00 -> grouper_tiger
    {0xB6E532E2CA5A44DBull, 0xD8BCE1F1BD3FA62Dull},  // crf_gar_florida_m_00 -> gar_florida
    {0xB6F798137791350Dull, 0x4A594A7A0D9D03C3ull},  // crr_crocodile_american_m_01 -> crocodile_american
    {0xB778A297C781F9F8ull, 0xAE22E6B28544486Bull},  // crb_ibis_whiteamerican_m_00 -> ibis_whiteamerican
    {0xB8D81A56022438CDull, 0x5D58D8AF2D60591Full},  // crb_turkey_wildflorida_f_00 -> turkey_wild
    {0xBA83FD7BCC9015C9ull, 0x43681151F70FF6AEull},  // crb_oriole_baltimore_m_00 -> oriole_baltimore
    {0xBA88840521297B20ull, 0x94D64710DEB9B7E5ull},  // crb_pelican_whiteamerican_m_00 -> pelican_americanwhite
    {0xBF0968D0E726B44Cull, 0x3A08F546599B66B4ull},  // crm_dog_bulldogfrenchstray_m_00 -> dog_frenchbulldog
    {0xBFD0011105057E26ull, 0x0B803009F66F361Bull},  // crb_vulture_turkey_m_00 -> vulture_turkey
    {0xC141C11066A12B8Full, 0x54A5C353987C2DB5ull},  // crf_spadefish_atlantic_m_00 -> spadefish_atlantic
    {0xC225F547AA7BB0CBull, 0xEA2ADD49F82D877Bull},  // crm_fox_rareblack_m_00 -> fox_black
    {0xC24CB5299FDF7046ull, 0xD1F523D9D4C19891ull},  // crm_monkey_capuchinwhiteheaded_m_00 -> monkey_whiteheadedcapuchin
    {0xC4E07D71B2C0169Cull, 0xE3130C058EAB85F6ull},  // crb_oriole_orchard_m_00 -> oriole_orchard
    {0xC5B27CA43A97C6F4ull, 0x8DE0511AD6FF1B63ull},  // crb_frigatebird_magnificent_m_00 -> frigatebird_magnificent
    {0xC6E7E49266B1EE9Full, 0xC29BFDE843A20B05ull},  // crm_panther_black_m_00 -> black_panther_leonida
    {0xC70D3751ADB2F360ull, 0xC76E931EED63E171ull},  // crf_mackerel_spanishatlantic_m_00 -> mackerel_atlanticspanish
    {0xC8075BDF1823F37Eull, 0x7B518729612CEE7Cull},  // crb_duck_mutated_m_00 -> duck_mutated
    {0xC938B3B02E22482Cull, 0xE91D759DD33FAC16ull},  // crb_pigeon_rock_m_00 -> pigeon_rock
    {0xC968E5447A26CB76ull, 0x3A08F546599B66B4ull},  // crm_dog_bulldogfrench_m_00 -> dog_frenchbulldog
    {0xC9B1F3598F911CB1ull, 0x199B366E84613840ull},  // crm_dog_retrieverlabradorstray_m_00 -> dog_labradorretriever
    {0xC9F1FF591AA8C2E2ull, 0x5A1D69F5BA3FF1EEull},  // crb_ibis_glossy_m_00 -> ibis_glossy
    {0xCAFD90900985BFF8ull, 0x9639C7B543B39556ull},  // crm_goat_alpine_f_00 -> goat_alpine
    {0xCB7E79FB88843E3Bull, 0xF309410724338A8Cull},  // crb_caracara_crestednorthern_m_00 -> caracara_crested
    {0xCBA22053E601503Aull, 0x082378D2814E9BA1ull},  // crm_dog_shepherdgerman_f_00 -> dog_germanshepherd
    {0xCBA36F16F60127ABull, 0x87A73E0AEF8E4C8Aull},  // crf_shark_tiger_m_00 -> shark_tiger
    {0xCC163C23E5B4C53Aull, 0x75AB1F83B6E48D6Full},  // crr_alligator_american_m_02 -> alligator_american
    {0xCCE78F4460AAE5DEull, 0xE2C22F230CCFDABDull},  // crb_sandpiper_spotted_m_00 -> sandpiper_spotted
    {0xCE236E48E657B076ull, 0x03279C0F244F848Bull},  // crm_otter_riveramericannorth_m_00 -> otter_river
    {0xCF12CC90403B0EC9ull, 0xFA0F9D4E54020EF3ull},  // crb_cormorant_doublecrested_m_00 -> cormorant_doublecrested
    {0xD067B5F0EDEAFCCFull, 0x62FFCF43D1FC755Bull},  // crm_dog_rottweilerstray_m_00 -> dog_rottweiler
    {0xD0D9D90B4952D157ull, 0x550EFF98F9CC4830ull},  // crm_dog_chihuahuastray_m_00 -> dog_chihuahua
    {0xD0EC2CA8803C2C63ull, 0xD26EF43F1970D258ull},  // crb_eagle_bald_m_03 -> eagle_bald
    {0xD2EB9FFBE65A59E4ull, 0x6A4A412D2DD98869ull},  // crf_herring_threadatlantic_m_00 -> herring_thread
    {0xD4895EB93B0B210Dull, 0x00EE8C7EBA21ECD1ull},  // crm_skunk_spottedeastern_m_00 -> skunk_spotted_eastern
    {0xD4B6BD5542F359A2ull, 0x201772846BB659C8ull},  // crb_chicken_leghorn_f_00 -> chicken_leghorn
    {0xD5A1FD9B84AE619Aull, 0x861D35B81558E884ull},  // crb_spoonbill_roseate_m_00 -> spoonbill_roseate
    {0xD6E4129A62C09770ull, 0xE8182C2944249F5Dull},  // crm_boar_wild_m_01 -> boar_wild
    {0xD824844D21A18524ull, 0x75AB1F83B6E48D6Full},  // crr_alligator_american_m_00 -> alligator_american
    {0xD955E0D015E02B62ull, 0xCEFF4A383784F383ull},  // crb_pelican_browneastern_m_00 -> pelican_easternbrown
    {0xD9FAD6DC1C50C60Cull, 0xAC73E0B422B029A2ull},  // crr_tortoise_gopher_m_00 -> tortoise_gopher
    {0xDA416CD962204047ull, 0x5B1FA8EC32E9AA0Aull},  // crr_snake_rattlediamondbackeastern_m_00 -> snake_rattle_diamondback_eastern
    {0xDBBA7C3D07B76953ull, 0xD34E92C51B822C62ull},  // crm_dog_collieborder_m_00 -> dog_bordercollie
    {0xDD7F9E77506B9B78ull, 0xE8E8B7BDBB99B2EFull},  // crm_whale_sperm_m_00 -> whale_sperm
    {0xDD858E36C43748F1ull, 0x5107024122DF4EC2ull},  // crm_dog_boxer_m_00 -> dog_boxer
    {0xDF44DF5198CAF527ull, 0x1AACFD9A8E71EA54ull},  // crm_coyote_m_00 -> coyote
    {0xE07715A62483A78Full, 0x40691A51A8E59DB3ull},  // crf_eel_morayspotted_m_00 -> eel_moray_spotted
    {0xE33C86AE4646CB4Eull, 0xC86A6020328D3972ull},  // crm_panther_legendary_m_00 -> legendary_panther
    {0xE3B9AC6FEE19E020ull, 0xE2CF2E68DD92924Aull},  // crf_tuna_yellowfin_m_00 -> tuna_yellowfin
    {0xE502DFE97EC6494Eull, 0x597D117E1D7EA575ull},  // crm_dog_terrierbullpitamericanstray_m_00 -> dog_americanpitbullterrier
    {0xE5AC21F019D0FEABull, 0x369BCD2DCFE3C3BDull},  // cra_frog_bullamerican_m_00 -> frog_americanbull
    {0xE63EE319C8A9EFB1ull, 0xE9CF5D1B5B9B0F43ull},  // crm_raccoon_northern_f_00 -> raccoon_northern
    {0xE69175F200B551C1ull, 0x9919EAE6E9AA2190ull},  // crm_cat_shorthairamerican_m_00 -> cat_americanshorthair
    {0xE6BB03754CFEC831ull, 0xE69A1A62DFA2FBCBull},  // crb_parrot_macawblueyellow_m_00 -> parrot_blueyellowmacaw
    {0xE7F7F58DC54686D9ull, 0x078EF96A23F2ADBDull},  // crm_tiger_bengal_m_00 -> tiger_bengal
    {0xE8F0840C0C341E94ull, 0x819D65371B36F6F7ull},  // crm_chimpanzee_western_m_01 -> chimpanzee
    {0xE90F78054BF7F874ull, 0x947321A36A31E9ABull},  // crc_crab_stoneflorida_m_00 -> crab_floridastone
    {0xEB46F3055CFCD3B6ull, 0xAE3CE729414385AAull},  // crm_dog_maltese_m_00 -> dog_maltese
    {0xEC7925849ED0145Cull, 0x0C5EFCFCDAE40134ull},  // crb_heron_bluegreat_m_00 -> heron_greatblue
    {0xED4418E4994E2A59ull, 0x83C5BFF689A3BD1Bull},  // crm_dog_carolina_m_00 -> dog_carolina
    {0xEDAC520B2013A1B1ull, 0x37131DEE3C84E127ull},  // crm_whale_humpback_m_00 -> whale_humpback
    {0xEEB14C64725932D6ull, 0x8670317BEEFCFD63ull},  // crm_dog_foxhoundamericanstray_m_00 -> dog_americanfoxhound
    {0xEFF1C667AF06119Dull, 0x533432AEE1C1550Dull},  // crb_parrot_macawscarlet_m_00 -> parrot_scarletmacaw
    {0xF0BB751A736358B5ull, 0x86F7D84473355FB4ull},  // crb_stork_wood_m_00 -> stork_wood
    {0xF214BEDDCCA5D317ull, 0x8670317BEEFCFD63ull},  // crm_dog_foxhoundamerican_m_00 -> dog_americanfoxhound
    {0xF2ECFE4F3DADC788ull, 0x95C49293DCAD0298ull},  // crf_chubsucker_lake_m_00 -> chubsucker_lake
    {0xF32D888726E0B25Eull, 0x83C5BFF689A3BD1Bull},  // crm_dog_carolinastray_f_00 -> dog_carolina
    {0xF3928FEB8B3A9E6Aull, 0x730AA1768CA60897ull},  // crm_dog_malinoisbelgian_f_00 -> dog_belgianmalinois
    {0xF4023397EF3B54C1ull, 0x9596B5F1A3A343DFull},  // crb_chickadee_carolina_m_00 -> chickadee_carolina
    {0xF531FC253EC0DCAAull, 0x035060449A9285E2ull},  // crb_gull_herringamerican_m_00 -> gull_americanherring
    {0xF54FE917BD4C3602ull, 0xC4A0019903135E4Full},  // crb_flamingo_american_m_00 -> flamingo_american
    {0xF57BB1C97ED148F6ull, 0xFBA694A08806FC8Bull},  // crb_dodo_generic_f_01 -> dodo
    {0xF5AFAB9D3DC3D199ull, 0xB4CB06A3A3688706ull},  // crr_iguana_green_m_00 -> iguana_green
    {0xF5D268E5D381D898ull, 0xA74BAC7EF4B49A90ull},  // crr_snake_pythonburmese_m_00 -> snake_python_burmese
    {0xF85DA27F7CF047AEull, 0x01D3DD6944963953ull},  // crb_duck_pekinamerican_m_00 -> duck_americanpekin
    {0xF91F69A1FA7E3482ull, 0xBF3DED1BFCA0C410ull},  // crf_damselfish_yellowtail_m_00 -> damselfish_yellowtail
    {0xF9E6D0D00315F95Full, 0x415272C5492AD2DEull},  // crf_hogfish_generic_m_00 -> hogfish
    {0xFB70E5F41A8EB361ull, 0xE9CF5D1B5B9B0F43ull},  // crm_raccoon_northern_m_00 -> raccoon_northern
    {0xFC68E808B510F820ull, 0x009C694E9F06C61Full},  // crm_bobcat_florida_m_00 -> bobcat_florida
    {0xFF5E4870D8D101D6ull, 0x510927945BF05275ull},  // crb_pelican_mutated_m_00 -> pelican_mutated
    {0xFF86739986095A63ull, 0x65529EE46D6A1D88ull},  // crb_swan_trumpeter_m_00 -> swan_trumpeter
};

// catalog_sp.zmt map 50b297c8, item ID -> A26A72DD entry of type
// AB4B056D -> 5000F2EE. Excludes silhouettes and variant-only rows.
inline constexpr Binding weapons[] = {
    {0x01B42DD9u, 0x0484A1DB4AF846DFull},
    {0x0208AC5Fu, 0x7B5D1ECCE954BB67ull},
    {0x027DF103u, 0xC7EA9BC5D7EEE228ull},
    {0x13A8DC79u, 0x36F17A57A308011Eull},
    {0x1CDD313Eu, 0xB4FFA0A94152FA55ull},
    {0x1D1EABBBu, 0x3A99760567D08B64ull},
    {0x1F1A340Cu, 0xB1BF96A705D2544Dull},
    {0x1FEF3CBDu, 0xA3F4506D4B50CE39ull},
    {0x218CBD7Du, 0x6E858DB58F5A2BEDull},
    {0x241C85A2u, 0x3049C80DA0CE7E14ull},
    {0x25DCBACCu, 0x0FFFD4B6D3A371D3ull},
    {0x25EAE03Cu, 0xC3699CB10F752C89ull},
    {0x298D4E30u, 0xA214196A68DBA913ull},
    {0x29E48687u, 0xFB03B9530FE97961ull},
    {0x29EB8AE0u, 0xF608BA391808452Dull},
    {0x2ADA4BA0u, 0x987928894D1E2D2Eull},
    {0x2B14D923u, 0xDDF9FCAAB86696A1ull},
    {0x2E40179Cu, 0x448C1ADA49161F3Full},
    {0x2EDAFB4Bu, 0xA72BF84090CFA2FCull},
    {0x2F824957u, 0x553321006931913Bull},
    {0x300AEA9Fu, 0x3AC59655B6AE8FE2ull},
    {0x304358EDu, 0x25F7E15BB92E4F4Aull},
    {0x362C337Eu, 0x29F45D1CA0261D0Dull},
    {0x3A7F4DE1u, 0x1C0632D580F7CD0Aull},
    {0x3B209582u, 0x3B4B26E757C11C38ull},
    {0x3BB4EDF6u, 0x51DAE9904314692Full},
    {0x3DB03763u, 0x2174427A56FF6BCAull},
    {0x3DEF9F33u, 0x77AC16EF09D0A08Dull},
    {0x40C2BFB8u, 0x5A8828D4DE5B20C0ull},
    {0x42A2194Au, 0x86ABB31FD9DFDB9Aull},
    {0x44B3E022u, 0x05FA1544347F2D21ull},
    {0x48281305u, 0x1F3B3EA39307FD58ull},
    {0x4969611Cu, 0x7843979D3AC0517Full},
    {0x517AB3F0u, 0x9FD46B264FA6FA8Dull},
    {0x535741A4u, 0x5D83D63F24BAC900ull},
    {0x5694B416u, 0x40EA16FC1E663A24ull},
    {0x573FE73Au, 0x380182E26DE9BE69ull},
    {0x57DF654Fu, 0x00C5F554F797FB25ull},
    {0x5875B5DCu, 0xD4088950DC370E89ull},
    {0x58A6DAA2u, 0x7D16612A59DC78C1ull},
    {0x5DD5E66Du, 0x1594E53EA8AC7D61ull},
    {0x5DDF8E20u, 0xA3F4506D4B50CE39ull},
    {0x5EA6E528u, 0xC2F28D82AD38ABDCull},
    {0x62315124u, 0x2E7F9E0200D7712Full},
    {0x63701876u, 0xA065CBB863A2A541ull},
    {0x63900E61u, 0xD8E16398D7A2A2E9ull},
    {0x6531E559u, 0x0A2D92079C66B02Cull},
    {0x665A20B5u, 0xA35CF169267CA5ECull},
    {0x6B992EEEu, 0x8628420CD1CE12AEull},
    {0x6D3C24F6u, 0x64C592969CD36DA9ull},
    {0x6EE185ACu, 0xF94EFA1F1FCF19C9ull},
    {0x7115D13Au, 0x9417C3FD560C702Eull},
    {0x72E7B75Cu, 0x2AFCE452B69FF5C2ull},
    {0x73C0E6BDu, 0x055171CFAF03BF02ull},
    {0x74FBF8D2u, 0x8881F24B3AC9FEC8ull},
    {0x77080F3Eu, 0xEAEC6451D9E57175ull},
    {0x78F78BADu, 0x5A449E40013E8227ull},
    {0x796A1F2Au, 0x2E77F6F96A29ADE1ull},
    {0x7B806ACEu, 0x006DDFF2BB2B41F2ull},
    {0x817F229Bu, 0x8743C86CDA6AD42Eull},
    {0x82ACE2D4u, 0xA263F3D7B0FC30FDull},
    {0x8A47693Cu, 0x1E27BEC08C5BE4ECull},
    {0x8A545EC9u, 0x6DF98F68818DCAB7ull},
    {0x8D6185FCu, 0x56403E51FC305FD9ull},
    {0x92B24A47u, 0x89B4DEFC20766852ull},
    {0x98E79C22u, 0x5981500BE7A16AF6ull},
    {0x9A605B86u, 0xB2D6997EBA7D0625ull},
    {0x9B877501u, 0x806F4AE05A557B93ull},
    {0x9BFBEA47u, 0x430623630D00D0D1ull},
    {0x9C7767FEu, 0x45BDB927943642CBull},
    {0x9FCAD864u, 0xC52CBA11016DA743ull},
    {0xA0F6D6A7u, 0x3CDB1BD346BBF5D1ull},
    {0xA120AF7Bu, 0x0C1172252AB59C12ull},
    {0xA17B7528u, 0x2A18033E9B69B874ull},
    {0xA2FB1CAEu, 0xC195488543E5143Aull},
    {0xA4C51AAEu, 0x319E627B8BAB7B85ull},
    {0xA6023444u, 0x97E2F0503A9F91DEull},
    {0xA856495Au, 0x7F3120FBE6C17119ull},
    {0xA96D4140u, 0xF35F6D13097B50D3ull},
    {0xACBF3E81u, 0xDE55216BE51CAC80ull},
    {0xB0942FB7u, 0x03245BAC152460E1ull},
    {0xB371B958u, 0xB3E52EB86C1CE4B4ull},
    {0xB46F4EFEu, 0xE6A4BDC58455201Eull},
    {0xB77A8708u, 0x5A6E9C96BF3DB89Bull},
    {0xBB98E9A9u, 0x58035B3FA0D36B6Cull},
    {0xC24E18BFu, 0x5DB88ED5A78FCE29ull},
    {0xC35C9BF1u, 0x898ED811D69DCA6Cull},
    {0xC4E9D4EDu, 0xEE33E7BD9AA5EF8Dull},
    {0xC64CC482u, 0x7CC39510DF651868ull},
    {0xCCCA787Du, 0x457D00B6159906D2ull},
    {0xCD41EFD4u, 0x6AD5630E805DE3E2ull},
    {0xCECD88ABu, 0x875C789BC2A45658ull},
    {0xCF339C0Du, 0xC0BFD40F313BCA08ull},
    {0xD17E2826u, 0x5A431E2067CA6D95ull},
    {0xD1882243u, 0x405EB52EB289F993ull},
    {0xD20C3144u, 0xD2384D96D1BCCE0Dull},
    {0xD39BACD9u, 0xAA8C63A1D6F91095ull},
    {0xD5B28DE0u, 0x4ECF58387FAF1EA2ull},
    {0xDC972F17u, 0x109EAA8BD63BF1B6ull},
    {0xDD26FA33u, 0xEA117C62DBA42440ull},
    {0xE685E32Fu, 0x149F71498D2A65E0ull},
    {0xE9578D10u, 0xB18FED5D509CF737ull},
    {0xEBA4BBDEu, 0xC4BD3E5E103C3920ull},
    {0xEC26DA4Au, 0xFF98980774FE9C63ull},
    {0xED6E6008u, 0x35033DB14F5A016Eull},
    {0xEDDA1BF8u, 0xE5994AB68C0D5C4Bull},
    {0xF238661Cu, 0xF539EDA79B4BA5CDull},
    {0xF2FB85F4u, 0x2FCEFFB2310F5BADull},
    {0xF591E1D5u, 0x3B613984B5A78FAFull},
    {0xF59F9D17u, 0x51DAE9904314692Full},
    {0xF6A49C8Cu, 0x3386BBCA0273B2D2ull},
    {0xF6F083A9u, 0x4705F9A4F47D3414ull},
    {0xFB1F3128u, 0x7875C7574E1F90A3ull},
};

inline constexpr Binding items[] = {
    {0x02874CE7u, 0x99EA7DF277789C02ull},
    {0x083E46A4u, 0x9AB0AC980D99A739ull},
    {0x09B0EC87u, 0xC3A7C04FCEDDF9DBull},
    {0x0C464432u, 0xC3A7C04FCEDDF9DBull},
    {0x11B52F05u, 0xFC16B7518B1A81EDull},
    {0x1447376Bu, 0x223D3B5771BD8D77ull},
    {0x1E04E7AFu, 0xC3A7C04FCEDDF9DBull},
    {0x2344AD8Cu, 0x018B39B318C42F6Full},
    {0x2C9435B6u, 0xB706AEAF872D14BEull},
    {0x2D06662Eu, 0x39ACCB159FBE5E6Dull},
    {0x38AA25DFu, 0x419765522D6DA1BCull},
    {0x3C9C3511u, 0xB0910C7C0F341B2Bull},
    {0x446B2FFDu, 0x3750040FE766678Cull},
    {0x4585125Au, 0x965A4AAF8C012CCCull},
    {0x54E65FBAu, 0xE695461CD6507694ull},
    {0x58477DF4u, 0x38720C5FFB257F16ull},
    {0x5D2BDB2Eu, 0x650DC3FCC6DB49E4ull},
    {0x700874C8u, 0xE9A0049E1A863868ull},
    {0x849EFA14u, 0x3C63B2AD1AD99D79ull},
    {0x8F07F1C7u, 0x052611191306ED95ull},
    {0x8F9D8CFAu, 0xDB84E2EAEB0BBFCAull},
    {0x961EDE90u, 0x68F9148E5C4D6549ull},
    {0xA1DE5A95u, 0x3B37AC20239387F4ull},
    {0xAD4C3FAFu, 0xEABBEE4325F97B26ull},
    {0xB09043FBu, 0xCF3270D9B69C86AFull},
    {0xB15E672Fu, 0x38720C5FFB257F16ull},
    {0xB1A3C751u, 0xBDEFB5C032613C19ull},
    {0xB86E6A13u, 0xC5611F943F838599ull},
    {0xBEFB879Fu, 0xD325AA599ED8D75Aull},
    {0xBFD0C5C4u, 0xAB2244216A38F777ull},
    {0xC4068DE5u, 0x8345FE1B4D5C075Cull},
    {0xC7E59BACu, 0x4F89D5B5D595403Cull},
    {0xC8F1C812u, 0xF7032C39AE164B47ull},
    {0xD2801C3Fu, 0xFEFBE5F97044B7EFull},
    {0xD298FD10u, 0x770956398DB43901ull},
    {0xDBECA8C0u, 0xD8D35EB7B833B151ull},
    {0xE60D02F5u, 0x30E488F5E9557ED0ull},
    {0xED5FEE9Fu, 0xA1EC5BF505DE3A2Full},
    {0xF0C21B48u, 0xBD20ABDF40E4E74Full},
    {0xF772480Au, 0xC3A7C04FCEDDF9DBull},
};

// Object model A56A5DFC in 0622EDA3/C53812FF -> item ID -> same icon
// lookup as above. Exclude models associated with conflicting icons.
inline constexpr Binding props[] = {
    {0x062C98419A15F437ull, 0xD8D35EB7B833B151ull},  // prop_am_vape_01b
    {0x0DEC53ACCA6F7770ull, 0xA35CF169267CA5ECull},  // prop_am_basketball_01a
    {0x166BFCE4A0CFB975ull, 0xC195488543E5143Aull},  // prop_am_fuel_can_01a
    {0x45B51F114EA5ED55ull, 0x006DDFF2BB2B41F2ull},  // prop_am_tennis_racket_01a
    {0x6617D8869E9FB710ull, 0xD325AA599ED8D75Aull},  // prop_am_com_drugs_weed_bagged_01a
    {0x7E59C56EDCFF8ECEull, 0x38720C5FFB257F16ull},  // prop_am_rum_saltysquid_bottle_01a
    {0x954972CC61470DE4ull, 0x3B37AC20239387F4ull},  // prop_am_joint_01a
    {0xB1DBBDCB99195042ull, 0x39ACCB159FBE5E6Dull},  // prop_am_com_pills_bottle_02a
    {0xB70B0947AD626E7Bull, 0x3C63B2AD1AD99D79ull},  // prop_am_com_drugs_mushrooms_bagged_01a
    {0xC3FD797A0FA6A16Cull, 0xB706AEAF872D14BEull},  // prop_am_ped_cigar_01a
    {0xC5A1B1AAD79B45B7ull, 0x99EA7DF277789C02ull},  // prop_am_player_parachute_ram_bag_01a
    {0xCFFB5AC427DF0E09ull, 0x0FFFD4B6D3A371D3ull},  // prop_am_pool_cue_01a
};

}  // namespace picture_keys
