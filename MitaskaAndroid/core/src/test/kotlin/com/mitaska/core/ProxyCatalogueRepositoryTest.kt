package com.mitaska.core

import kotlin.test.Test
import kotlin.test.assertFailsWith

class ProxyCatalogueRepositoryTest {
    @Test
    fun refusesPlainHttpEndpoint() {
        assertFailsWith<IllegalArgumentException> {
            ProxyCatalogueRepository(
                endpoint = "http://127.0.0.1:8000/v1/catalogue",
                verifier = CatalogueVerifier("AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA=")
            )
        }
    }
}
