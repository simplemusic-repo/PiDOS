/* v1.85 (issue #60): what pairing over Bluetooth LE computes, with the examples
 * of the Bluetooth specification (Vol 3 Part H, 2.2.3, 2.2.4 and appendix D),
 * of RFC 4493, and keys made with OpenSSL. SPDX-License-Identifier: MIT */
#include "lecrypt.h"
#include <assert.h>
#include <stdio.h>
static uint8_t B[24][80]; static int bi;
static const uint8_t *h(const char *s) { uint8_t *o = B[bi++ % 24]; int n = 0; for (; *s; s++) { if (*s == ' ') continue; int v = 0; for (int k = 0; k < 2; k++, s++) v = v << 4 | (*s <= '9' ? *s - '0' : (*s | 32) - 'a' + 10); s--; o[n++] = (uint8_t)v; } return o; }
#define EQ(a, s, n) assert(!memcmp(a, h(s), n))
static const char *const ecv[][5] = {
    { "69d6687eb21842edf8f4b216bb6d301d630e89402686074dbf93529d36853b0c", "0291cd90dcc64b0ec64a5f51e2f05bc3391e1309b3735a02a1306a31265a265b", "7fa80400f388cbd86beeda3b9b29c2229b98dd142d85ada575cd6848718a9bd9", "4fcd27e73295a06c3f769901b19d3527ebb8258bb276b1be22b83536af3b5d49", "6f5792a67e3832f0d99287a1b7df7b849760f410f39b548a331944f158fa0dcc" },
    { "cc3d51711ef4290b13af3b546d70d2d6e5f5f31fd248a0e9aebb27895ab79d55", "b359a0284fc4bf3ecc6df909ffef7d8e17bb9d64ba747d5396e3877505a4e57b", "5bc4d9311577d0f38e921e744023919ef664a5b5ae3b71388049ffd4a0fc75d0", "60760f67ca480321034089d04db1cd5f1f0a38c120ca09ca45bfe33219c3ed0a", "eaf451c48f6f1f6ca8e1f11f6089a86788c1a5389057afb17f398f7f2cc35901" },
    { "9c2030646708885e10362033e4d849433a096d09b8ad9d43b743b93b46598927", "fe452adc57ac5ee87e015db34a6300917f0ceb885699baa18b103fc26973a5da", "ba14dd51398e7b554aa37447d82482e27a2f1ba472e61fa2969927b32a7fc36f", "b560ca057eca57e87e129c9b8d6c9b3a3320d478599c4e98f4b9db701553746a", "51b62c86479d752fded738e1c1af671e5b298ab3630107261fdfd61717ebe0c5" },
    { "dfee93c073e2cddac3350e91c6f99cbc5803e919b0e9fa6ab5487c1cebb128a9", "272da9ce6db47eb225ec20f7a91c79c0e186f2cd0b188f60715a648bcd7e93d9", "53e54768e2713860ba435580cceb9170c99c9faf82ee40eb242730a0d6c8c544", "1acd266c8dd2e00ad3512656e47c5b88ff80d6675034d4c0ade71a237b56f22a", "25c8b477e99141f4fae29f5fc417d1dc2afa2fc287a3ecc886acf92fe4dc039e" },
    { "69028cbabe06e3ec1a8b81f290d0fba584b6915132ff090354717bd502e0919a", "4a2a4c62cd53b6eb685e25318fb139af7cfaa7e2f9a864129918b39b826420bf", "f795eb8afebc626827c57a0b52fa883c7aa26e5afa3055c0e7087895f46342bb", "a33875ddf51e13b0f7912fd1b0c66fae7d5e37d7eb8ae133702894aef56567f3", "c0ab499bbf915743fa815f4341f951ddcc3467ecc8658367e5f4f6f4c7fb4234" },
    { "94fc27267066f5a7f1ae34a925806596a8f5bcf9cbf0308a03270a0a4fd08ec0", "991dfc9afd40d918159f1d91adf6faa6d248d9021f25feda93a2bf11580057c8", "52116eb74d59e8bbc13c084ef8e33c64d762cc982896fb4d6ce237a36fc2b772", "a44fe642667bff4f67449d86c0d46c7348edb2f8c3fdd873463d380e2f6cc1b8", "2d5dc7aafce7455590b37f74e502abfe18ad3508b80e37c6dc0353726ec747a3" },
    { "20ada046254ba2b395157b9b6d892d66457661f1544cedcfc03500153d82fe0d", "55966e37f0410ad9fb7b0daf7f80b453ce48e6cf5d323290540fb7b9d4500d55", "be80711f92ef218312e7a5ef36031b1b05a6f133859571da04aecc4582931c54", "21f40db66c743684310d226005712599d9dceb24069b671961d2438b599ec684", "e8060172fa64ab03efa0942af1216aee2fd3df293aab7cc9a439a299aea49990" },
    { "e636958a29061bdb89aa161971dfde5baa994f58d42ed57dfd39a9861e8e1c41", "cffc448cd30bd5fc8bc62677868be186e56f5451fede451e7964fc31478b6b00", "b2350061ad38034da93d7d51c7252c74d0a91d9606891f719c802e2aa8c98cda", "340ca2279e3c836414ff9926bb861f0c18c3ad65008238c3c47c634e7ed97e10", "97a13b96b931d0d095158eb7371fbc5769d3c5181c26bfa4af248fe2f8b6c0aa" },
    { "ccbe4496c3e2f76cf7260b28c143d9887568f5d4bc617abcf3ae7ac6783d9742", "70f1057ffd262795632e1681eda6112b3ab740924bfbd5620c6ea7be83597aef", "8614d61ef46d8dcabb3c7b4d14784d26c41db630892440e049e39aaa67e78585", "4744cfdde515d2e5639b66b9f0ecfea9cd7feef7884e309ce33d1e92de04ecc4", "f0767d1882639c7f22948bee49ee87b11aea404907fb56e204e421ac4ff686c5" },
    { "f6b19e2bdbee071ea655e1f1fc5c1796f076e3718b43c9513a8ea758a49bea44", "4642abca4b906f58a7276b075937e7eaaf58a3ef2405bdf2ff229a7731665876", "4a3588e7dd9628bee51641fcb6ecf451e9101093476bd76182d38c58f384b81d", "a87ce6034bf895ef14befd9bd5b26d5621bb58314adf815d3c7bf475da8f2dd1", "d1e70775bf72a505d8b008f6e8e290e2b3a3774b1e0c19bb634cc55031846468" },
    { "8b2779b348356c52220cb957a8eefc1e968e9adc454cc608c29968184e34db3d", "014c2f16946fa00af6896b62c6fe93290d61da7be1c5612c94d8f71c5c55b38d", "909c60d4b48c70aa4472e67513fbf747f747b1fb823aa54f4f424013286a1f78", "9487d7d77d9c4439bcfb63ddaf92172b98424eca80d3ad198d24afe675d1e64d", "30ca4a5190348f779e83edf966afc19a651e5a7227b3bc18d152519c7595534b" },
    { "be83c1a01f9bfa77a96964b83e0d18743646e6e183bcbc3cd636778385659a8b", "82eb65787701d6d91fdcaf1e2cdd6a228bfc8cc8d182e4dcd7f3fb27c94cd031", "1c00308a9f10d95e954a6cad80ab6662143208a2764ad962b6bb9644a443964e", "85534470cb2de52a4a09f5b6fdc35956ce187a336df06b1bec534c8b2c018160", "5d2bdbcaa10df15592f623fdc5b36e8aefb4b419ade763068e03fc659a980563" },
};
int main(void)
{
    uint8_t o[32], y[32], m[16], l[16];
    lc_c1(h("00000000000000000000000000000000"), h("5783D52156AD6F0E6388274EC6702EE0"), h("05000800000302"), h("07071000000101"), 1, h("A1A2A3A4A5A6"), 0, h("B1B2B3B4B5B6"), o);
    EQ(o, "1e1e3fef878988ead2a74dc5bef13b86", 16);
    lc_s1(h("00000000000000000000000000000000"), h("000F0E0D0C0B0A091122334455667788"), h("010203040506070899AABBCCDDEEFF00"), o); EQ(o, "9a1fe1f0e8b0f49b5b4216ae796da062", 16);
    lc_ah(h("ec0234a357c8ad05341010a60a397d9b"), h("708194"), o); EQ(o, "0dfbaa", 3);
    const char *k = "2b7e151628aed2a6abf7158809cf4f3c", *t = "6bc1bee22e409f96e93d7e117393172aae2d8a571e03ac9c9eb76fac45af8e5130c81c46a35ce411e5fbc1191a0a52eff69f2445df4f9b17ad2b417be66c3710";
    lc_cmac(h(k), h(t), 0, o); EQ(o, "bb1d6929e95937287fa37d129b756746", 16);
    lc_cmac(h(k), h(t), 16, o); EQ(o, "070a16b46b4d4144f79bdd9dd04a287c", 16);
    lc_cmac(h(k), h(t), 40, o); EQ(o, "dfa66747de9ae63030ca32611497c827", 16);
    lc_cmac(h(k), h(t), 64, o); EQ(o, "51f0bebf7e3b9d92fc49741779363cfe", 16);
    const char *u = "20b003d2f297be2c5e2c83a7e9f9a5b9eff49111acf4fddbcc0301480e359de6", *v = "55188b3d32f6bb9a900afcfbeed4e72a59cb9ac2f19d7cfb6b4fdd49f47fc5fd";
    const char *n1 = "d5cb8454d177733effffb2ec712baeab", *n2 = "a6e8e7cc25a75f6e216583f7ff3dc4cf", *a1 = "00561237 37bfce", *a2 = "00a713702dcfc1", *dh = "ec0234a357c8ad05341010a60a397d9b99796b13b4f866f1868d34f373bfa698";
    lc_f4(h(u), h(v), h(n1), 0, o); EQ(o, "f2c916f107a9bd1cf1eda1bea974872d", 16);
    lc_f5(h(dh), h(n1), h(n2), h(a1), h(a2), m, l); EQ(m, "2965f176a1084a02fd3f6a20ce636e20", 16); EQ(l, "69867911 69d7cd23980522b594750a38", 16);
    lc_f6(h("2965f176a1084a02fd3f6a20ce636e20"), h(n1), h(n2), h("12a3343bb453bb5408da42d20c2d0fc8"), h("010102"), h(a1), h(a2), o); EQ(o, "e3c473989cd0e8c5d26c0b09da958f61", 16);
    /* the specification's key pair */
    assert(lc_public(h("3f49f6d4a3c55f3874c9b3e3d2103f504aff607beb40b7995899b8a6cd3c1abd"), o, y)); EQ(o, u, 32); EQ(y, "dc809c49652aeb6d63329abf5a52155c766345c28fed3024741c8ed01589d28b", 32);
    for (unsigned i = 0; i < sizeof ecv / sizeof *ecv; i++) {
        assert(lc_public(h(ecv[i][0]), o, y)); EQ(o, ecv[i][1], 32);
        assert(lc_times(h(ecv[i][0]), h(ecv[i][2]), h(ecv[i][3]), o, y)); EQ(o, ecv[i][4], 32);
    }
    /* keys and points that are none */
    memset(o, 0, 32); assert(!lc_public(o, y, y)); memset(o, 0xff, 32); assert(!lc_public(o, y, y));
    uint8_t x[32]; memcpy(x, h(u), 32); x[31] ^= 1; assert(!lc_times(h(ecv[0][0]), x, h("dc809c49652aeb6d63329abf5a52155c766345c28fed3024741c8ed01589d28b"), o, y));
    memset(o, 0, 32); assert(!lc_times(h(ecv[0][0]), o, o, o, y));
    puts("Bluetooth LE pairing, the sums: ok");
    return 0;
}
