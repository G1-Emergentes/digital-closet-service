BEGIN;

CREATE FUNCTION public.mirage_import_catalog_garment(
    p_user_id uuid, p_catalog_item_id uuid, p_garment jsonb,
    p_kind text, p_has_image boolean, p_lookup_only boolean
) RETURNS jsonb
LANGUAGE plpgsql SECURITY INVOKER SET search_path = '' AS $$
DECLARE
    v_id uuid := (p_garment->>'id')::uuid;
    v_source text;
    v_existing public.garments;
BEGIN
    PERFORM mirage_private.assert_user(p_user_id);
    IF p_catalog_item_id IS NULL OR v_id IS NULL OR
       p_kind NOT IN ('ACQUISITION', 'EXHIBITION') OR p_kind IS NULL THEN
        RAISE EXCEPTION 'invalid catalog import' USING ERRCODE = '22023';
    END IF;
    v_source := CASE WHEN p_kind = 'ACQUISITION' THEN 'STORE' ELSE 'STORE_REFERENCE' END;

    PERFORM pg_catalog.pg_advisory_xact_lock(pg_catalog.hashtextextended(v_id::text, 0));
    SELECT g.* INTO v_existing FROM public.garments g WHERE g.id = v_id FOR UPDATE;
    IF FOUND THEN
        IF v_existing.wardrobe_id IS DISTINCT FROM mirage_private.wardrobe_of(p_user_id)
           OR v_existing.source <> v_source
           OR NOT EXISTS (SELECT FROM public.store_garment_references r
                          WHERE r.garment_id = v_id AND r.catalog_item_id = p_catalog_item_id) THEN
            RAISE insufficient_privilege;
        END IF;
        IF v_existing.deleted_at IS NOT NULL AND p_kind = 'EXHIBITION' AND NOT p_lookup_only THEN
            UPDATE public.garments SET deleted_at = NULL WHERE id = v_id;
        END IF;
        RETURN jsonb_build_object('garment_id',
            CASE WHEN v_existing.deleted_at IS NOT NULL AND p_kind = 'EXHIBITION'
                 AND p_lookup_only THEN NULL::uuid ELSE v_id END);
    END IF;
    IF p_lookup_only THEN
        RETURN jsonb_build_object('garment_id', NULL::uuid);
    END IF;

    PERFORM public.mirage_create_garment(p_user_id, p_garment);
    UPDATE public.garments SET source = v_source WHERE id = v_id;
    INSERT INTO public.store_garment_references(garment_id, catalog_item_id)
    VALUES (v_id, p_catalog_item_id);
    IF p_has_image THEN
        PERFORM public.mirage_set_garment_image(p_user_id, v_id, v_id);
    END IF;
    RETURN jsonb_build_object('garment_id', v_id);
END
$$;

REVOKE EXECUTE ON FUNCTION public.mirage_import_catalog_garment(uuid, uuid, jsonb, text, boolean, boolean)
FROM PUBLIC, anon, authenticated;
GRANT EXECUTE ON FUNCTION public.mirage_import_catalog_garment(uuid, uuid, jsonb, text, boolean, boolean)
TO service_role;
GRANT SELECT, INSERT ON public.store_garment_references TO service_role;

COMMIT;
