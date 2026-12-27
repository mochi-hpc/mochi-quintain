/*
 * (C) 2026 The University of Chicago
 *
 * See COPYRIGHT in top-level directory.
 */

/* Check that the flags passed to quintain_work() reach the provider.
 *
 * The provider has a poolset whose only buffer is smaller than the bulk
 * transfer requested here. A request with QTN_WORK_USE_SERVER_POOLSET must
 * therefore fail, while a request without it must succeed, the provider
 * allocating a buffer for it.
 */

#include <stdio.h>
#include <stdlib.h>
#include <margo.h>
#include <quintain-client.h>
#include <quintain-server.h>

#define PROVIDER_ID 1
#define POOL_SIZE   4096
#define BULK_SIZE   (2 * POOL_SIZE)

static int check_work(quintain_provider_handle_t qph, int flags, int expected)
{
    static char bulk_buffer[BULK_SIZE];
    int         ret;

    ret = quintain_work(qph, 128, 128, BULK_SIZE, HG_BULK_PULL, bulk_buffer,
                        flags);
    if (ret != expected) {
        fprintf(stderr, "Error: quintain_work(flags=%d) returned %d, not %d\n",
                flags, ret, expected);
        return 1;
    }
    return 0;
}

int main(void)
{
    struct quintain_provider_init_info args
        = QTN_PROVIDER_INIT_INFO_INITIALIZER;
    margo_instance_id          mid;
    quintain_client_t          qcl;
    quintain_provider_handle_t qph;
    hg_addr_t                  addr;
    int                        failures = 0;
    int                        ret;
    int                        i;
    char                       config[256];

    mid = margo_init("na+sm", MARGO_SERVER_MODE, 0, 0);
    if (mid == MARGO_INSTANCE_NULL) {
        fprintf(stderr, "Error: margo_init()\n");
        return EXIT_FAILURE;
    }

    snprintf(config, sizeof(config),
             "{\"poolset_npools\": 1, \"poolset_nbuffers_per_pool\": 1, "
             "\"poolset_first_buffer_size\": %d}",
             POOL_SIZE);
    args.json_config = config;

    ret = quintain_provider_register(mid, PROVIDER_ID, &args,
                                     QTN_PROVIDER_IGNORE);
    if (ret != QTN_SUCCESS) {
        fprintf(stderr, "Error: quintain_provider_register(): %d\n", ret);
        margo_finalize(mid);
        return EXIT_FAILURE;
    }

    if (margo_addr_self(mid, &addr) != HG_SUCCESS
        || quintain_client_init(mid, &qcl) != QTN_SUCCESS
        || quintain_provider_handle_create(qcl, addr, PROVIDER_ID, &qph)
               != QTN_SUCCESS) {
        fprintf(stderr, "Error: client setup failed\n");
        margo_finalize(mid);
        return EXIT_FAILURE;
    }

    /* alternate, so that a flags value that does not change is detected */
    for (i = 0; i < 2; i++) {
        failures += check_work(qph, 0, QTN_SUCCESS);
        failures
            += check_work(qph, QTN_WORK_USE_SERVER_POOLSET, QTN_ERR_ALLOCATION);
    }

    quintain_provider_handle_release(qph);
    quintain_client_finalize(qcl);
    margo_addr_free(mid, addr);
    margo_finalize(mid);

    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
