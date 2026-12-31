package com.nihent.waterfish;

import android.content.ContentProvider;
import android.content.ContentValues;
import android.database.Cursor;
import android.database.MatrixCursor;
import android.net.Uri;
import android.os.ParcelFileDescriptor;

import java.io.File;
import java.io.FileNotFoundException;

/**
 * ContentProvider implementing the Open Exchange (OEX) protocol so any
 * UCI chess GUI on Android can read WATERFISH engine metadata and open
 * the bundled native UCI executable directly.
 */
public class WaterfishEngineProvider extends ContentProvider {
    private static final String ENGINE_LIB = "libwaterfish.so";
    private static final String[] COLUMNS = new String[] {
        "name", "filename", "packageName", "versionCode"
    };

    @Override
    public boolean onCreate() {
        return true;
    }

    @Override
    public Cursor query(
            Uri uri,
            String[] projection,
            String selection,
            String[] selectionArgs,
            String sortOrder) {
        MatrixCursor cursor = new MatrixCursor(COLUMNS);
        if (getContext() != null) {
            cursor.addRow(new Object[] {
                "WATERFISH",
                ENGINE_LIB,
                getContext().getPackageName(),
                2
            });
        }
        return cursor;
    }

    @Override
    public ParcelFileDescriptor openFile(Uri uri, String mode) throws FileNotFoundException {
        if (getContext() == null) {
            throw new FileNotFoundException("Context unavailable");
        }
        String last = uri.getLastPathSegment();
        if (last == null || last.isEmpty()) {
            last = ENGINE_LIB;
        }
        if (last.contains("..") || last.contains("/")) {
            throw new FileNotFoundException("Invalid engine path");
        }
        File libFile = new File(getContext().getApplicationInfo().nativeLibraryDir, last);
        if (!libFile.exists()) {
            throw new FileNotFoundException("Engine binary not found: " + last);
        }
        return ParcelFileDescriptor.open(libFile, ParcelFileDescriptor.MODE_READ_ONLY);
    }

    @Override
    public String getType(Uri uri) {
        return "application/octet-stream";
    }

    @Override
    public Uri insert(Uri uri, ContentValues values) {
        return null;
    }

    @Override
    public int delete(Uri uri, String selection, String[] selectionArgs) {
        return 0;
    }

    @Override
    public int update(Uri uri, ContentValues values, String selection, String[] selectionArgs) {
        return 0;
    }
}
