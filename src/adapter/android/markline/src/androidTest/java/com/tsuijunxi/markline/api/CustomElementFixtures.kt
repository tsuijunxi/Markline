package com.tsuijunxi.markline.api

import android.content.Context
import android.view.View

/** Small fixture builders keep existing lifecycle assertions focused on native
 * behavior. SDK callers use one prepare callback returning a prepared product. */
internal fun elements(providers: Map<String, CustomElementProvider>): List<CustomElementRegistration> =
    providers.map { (tag, provider) -> CustomElementRegistration(CustomElementKey.tag(tag), provider) }

internal fun testHostedElement(layoutFunc: (Map<String, String>) -> CustomElementSize,
    renderFunc: (Context, Map<String, String>, Double, Double, Double) -> View): CustomElementProvider =
    testMeasuredElement({ attributes, _ -> layoutFunc(attributes) }, renderFunc)

internal fun testMeasuredElement(measureFunc: (Map<String, String>, CustomElementContext) -> CustomElementSize,
    renderFunc: (Context, Map<String, String>, Double, Double, Double) -> View): CustomElementProvider =
    CustomElementProvider { request, context ->
        val attributes = request.attributes + ("content" to request.body)
        val size = measureFunc(attributes, context)
        PreparedCustomElement.hosted(size, accessibilityText = request.body) { native, resolved, _ ->
            renderFunc(native, attributes, resolved.width, resolved.height, resolved.depth)
        }
    }

internal fun MarklineParam.customProvider(tag: String): CustomElementProvider =
    customElements.single { it.key == CustomElementKey.tag(tag) }.provider
