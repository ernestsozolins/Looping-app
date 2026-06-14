package com.looping.app

import android.Manifest
import android.content.pm.PackageManager
import android.os.Build
import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.core.content.ContextCompat
import androidx.lifecycle.viewmodel.compose.viewModel
import com.looping.app.ui.PermissionGate
import com.looping.app.ui.StudioScreen
import com.looping.app.ui.theme.LoopingTheme
import com.looping.app.viewmodel.StudioViewModel

class MainActivity : ComponentActivity() {

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContent {
            LoopingTheme {
                Surface(modifier = Modifier.fillMaxSize(), color = MaterialTheme.colorScheme.background) {
                    val vm: StudioViewModel = viewModel()

                    var granted by remember {
                        mutableStateOf(
                            ContextCompat.checkSelfPermission(this, Manifest.permission.RECORD_AUDIO)
                                    == PackageManager.PERMISSION_GRANTED
                        )
                    }

                    // Best-effort notification permission (Android 13+) so the
                    // ongoing recording notification is visible; not required for
                    // the foreground service to run.
                    val notifLauncher = androidx.activity.compose.rememberLauncherForActivityResult(
                        ActivityResultContracts.RequestPermission()
                    ) { }
                    fun maybeRequestNotifications() {
                        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU &&
                            ContextCompat.checkSelfPermission(this, Manifest.permission.POST_NOTIFICATIONS)
                            != PackageManager.PERMISSION_GRANTED
                        ) {
                            notifLauncher.launch(Manifest.permission.POST_NOTIFICATIONS)
                        }
                    }

                    val launcher = androidx.activity.compose.rememberLauncherForActivityResult(
                        ActivityResultContracts.RequestPermission()
                    ) { ok ->
                        granted = ok
                        if (ok) {
                            vm.onPermissionGranted()
                            maybeRequestNotifications()
                        }
                    }

                    if (granted) {
                        // Already granted across recompositions/relaunch.
                        androidx.compose.runtime.LaunchedEffect(Unit) {
                            vm.onPermissionGranted()
                            maybeRequestNotifications()
                        }
                        StudioScreen(vm)
                    } else {
                        PermissionGate(onRequest = { launcher.launch(Manifest.permission.RECORD_AUDIO) })
                    }
                }
            }
        }
    }
}
