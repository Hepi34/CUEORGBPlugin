using System.Runtime.Intrinsics.Arm;
using static System.Windows.Forms.VisualStyles.VisualStyleElement;



namespace CUEORGBPluginGUI
{
    public partial class CUEORGBPluginGUI : Form
    {
        public CUEORGBPluginGUI()
        {
            InitializeComponent();
        }

        private void CUEORGBPluginGUI_Load(object sender, EventArgs e)
        {
            // Check if the plugin is installed and look for paths.
            var icuePath = PathHandler.discoverIcuePath(this);
            var orgbPath = PathHandler.discoverOpenRGBPath(this);
            var pluginPath = PathHandler.discoverPluginPath(this);

            icuePathBox.Text = icuePath;
            orgbPathBox.Text = orgbPath;

            var running = true;

            // Check if both dlls are running by using the mutexes

            if (pluginPath != null)
            {
                if (running)
                {
                    pluginStatusText.Text = $"Plugin Status: Installed / Running";
                    installPluginButton.Text = "Reinstall Plugin";
                }
                else
                {
                    pluginStatusText.Text = $"Plugin Status: Installed / Not running";
                    installPluginButton.Text = "Reinstall Plugin";
                }
            }
            else
            {
                pluginStatusText.Text = "Plugin Status: Not Installed / Not running";
                installPluginButton.Text = "Install Plugin";
            }
        }

        public void Log(string message)
        {
            if (this.InvokeRequired)
            {
                this.Invoke(new Action(() => Log(message)));
                return;
            }

            string logLine = $"[{DateTime.Now:HH:mm:ss}] {message}{Environment.NewLine}";

            logTxt.AppendText(logLine);
        }


        private async void installPluginButton_Click(object sender, EventArgs e)
        {
            // Check if OpenRGB is installed, else download and move it to program files

            Log("Installation of Plugin started.");
            string orgbPath = PathHandler.discoverOpenRGBPath(this);
            if (orgbPath == null)
            {
                var doInstall = MessageBox.Show(
                    "OpenRGB not found. Would you like to download and install it now?",
                    "Install OpenRGB",
                    MessageBoxButtons.YesNo,
                    MessageBoxIcon.Question);

                if (doInstall == DialogResult.Yes)
                {
                    int result = await ORGBinstaller.InstallOrgb(this);
                    if (result != 0)
                    {
                        MessageBox.Show("OpenRGB failed to install. " +
                            "Please install OpenRGB manually or try again.",
                            "Installation Aborted", MessageBoxButtons.OK, MessageBoxIcon.Warning);
                        return;
                    }

                    string orgbPathAfterInstall = PathHandler.discoverOpenRGBPath(this);
                }
                else
                {
                    Log("Installation aborted due to missing OpenRGB dependency.");
                    MessageBox.Show("OpenRGB is required to install the plugin. " +
                        "Please install OpenRGB or manually select the path and try again.", 
                        "Installation Aborted", MessageBoxButtons.OK, MessageBoxIcon.Warning);
                    return;
                }

            }

            // Once ORGB is installed, configure it to autostart while starting the server as well
            // for now this will just take my example config and overwrite the users one. maybe do a diff in the future and merge

            // %appdata%\OpenRGB\OpenRGB.json
            // sample in app root next to exe

            Log("Trying to copy sample OpenRGB config to user appdata folder.");
            string targetPath = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), "OpenRGB", "OpenRGB.json");

            mainProgressBar.Value = (45);
            currentActionText.Text = "Current Action: Installing OpenRGB config file";

            if (targetPath == null)
            {
                File.Copy("DefaultResources/OpenRGB.json", targetPath, true);
            }
            else
            {
                Log("OpenRGB config already exists, asking for overwirte");
                var overwrite = MessageBox.Show(
                    "An OpenRGB config file already exists. Would you like to overwrite it?",
                    "Overwrite Config",
                    MessageBoxButtons.YesNo,
                    MessageBoxIcon.Warning);

                if (overwrite == DialogResult.Yes)
                {
                    File.Copy("DefaultResources/OpenRGB.json", targetPath, true);
                    Log("OpenRGB config overwritten.");
                }
                else
                {
                    Log("OpenRGB config not overwritten. Installation cancelled.");
                    MessageBox.Show("You must use the specific OpenRGB config file to install the plugin. " +
                        "Either manually look at the json file in the app directory and apply the needed " +
                        "settings or start the installation process again.",
                        "Installation Aborted", MessageBoxButtons.OK, MessageBoxIcon.Warning);
                }
            }

            // Also add to shell:startup to start ORGB minimized on boot. This will be done by creating a shortcut in the startup folder.

            string startCommand = orgbPath + "--startminimized --server";

            mainProgressBar.Value = (50);
            currentActionText.Text = "Current Action: Installing OpenRGB shortcut";

            // Create a shortcut in the user's Startup folder so OpenRGB starts minimized on boot
            try
            {
                string startupFolder = Environment.GetFolderPath(Environment.SpecialFolder.Startup);
                string shortcutPath = Path.Combine(startupFolder, "OpenRGB.lnk");
                string targetPathExe = orgbPath;
                string args = "--startminimized --server";

                Log($"Creating startup shortcut at: {shortcutPath}");

                // PowerShell one-liner using WScript.Shell to create the .lnk
                string psCmd = "$w=New-Object -ComObject WScript.Shell;$s=$w.CreateShortcut('" + shortcutPath + "');$s.TargetPath='" + targetPathExe + "';$s.Arguments='" + args + "';$s.WorkingDirectory='" + Path.GetDirectoryName(targetPathExe) + "';$s.IconLocation='" + targetPathExe + ",0';$s.Save()";

                var psi = new System.Diagnostics.ProcessStartInfo()
                {
                    FileName = "powershell",
                    Arguments = "-NoProfile -NonInteractive -ExecutionPolicy Bypass -Command \"" + psCmd + "\"",
                    CreateNoWindow = true,
                    UseShellExecute = false
                };

                using (var p = System.Diagnostics.Process.Start(psi))
                {
                    p?.WaitForExit(5000);
                }

                Log("Startup shortcut created (or already present).");
            }
            catch (Exception ex)
            {
                Log($"Failed to create startup shortcut: {ex.Message}");
            }


            // Start ORGB


            Log("Starting OpenRGB with server mode and minimized.");
            System.Diagnostics.Process.Start(startCommand);


            // Then install the plugin the the already discovered iCUE path
            // Ask the user to install another plugin in iCUE (pop up looping video). Then put confirm button.
            // Once done, taskkill iCUE
            // Scan devices from openrgb using command
            // Make json config file in the correct format 
            // Start iCUE

            // During all that update progress bar and status label as well as plugin status at the bottom
        }

        private void discoverIcuePath_Click(object sender, EventArgs e)
        {
            string icuePath = PathHandler.discoverIcuePath(this);
            if (icuePath == "0")
            {
                MessageBox.Show("iCUE not found. Please ensure iCUE is installed.");
            }
            else
            {
                icuePathBox.Text = icuePath;
            }
        }

        private async void discoverOrgbPath_Click(object sender, EventArgs e)
        {
            string orgbPath = PathHandler.discoverOpenRGBPath(this);
            if (orgbPath == null)
            {
                var doInstall = MessageBox.Show(
                    
                "OpenRGB not found. Would you like to download and install it now?",
                    "Install OpenRGB",
                    MessageBoxButtons.YesNo,
                    MessageBoxIcon.Question);

                if (doInstall == DialogResult.Yes)
                {
                    int result = await ORGBinstaller.InstallOrgb(this);
                    if (result != 0)
                    {
                        MessageBox.Show("OpenRGB failed to install. " +
                            "Please install OpenRGB manually or try again.",
                            "Installation Aborted", MessageBoxButtons.OK, MessageBoxIcon.Warning);
                        return;
                    }

                    string orgbPathAfterInstall = PathHandler.discoverOpenRGBPath(this);
                }
                else
                {
                    Log("Installation aborted due to missing OpenRGB dependency.");
                    MessageBox.Show("OpenRGB is required to install the plugin. " +
                        "Please install OpenRGB or manually select the path and try again.", 
                        "Installation Aborted", MessageBoxButtons.OK, MessageBoxIcon.Warning);
                    return;
                }

            }
        }

        private void exportLogButton_Click(object sender, EventArgs e)
        {
            // Check if there is anything to export
            if (string.IsNullOrWhiteSpace(logTxt.Text))
            {
                MessageBox.Show("The log is empty. Nothing to export.", "Information", MessageBoxButtons.OK, MessageBoxIcon.Information);
                return;
            }

            using (SaveFileDialog saveFileDialog = new SaveFileDialog())
            {
                saveFileDialog.Filter = "Text Files (*.txt)|*.txt|All Files (*.*)|*.*";
                saveFileDialog.Title = "Save Log File";
                saveFileDialog.FileName = $"Log_{DateTime.Now:yyyy-MM-dd_HH-mm-ss}.txt";

                if (saveFileDialog.ShowDialog() == DialogResult.OK)
                {
                    try
                    {
                        // Write all contents to the selected path
                        File.WriteAllText(saveFileDialog.FileName, logTxt.Text);
                        MessageBox.Show("Log exported successfully!", "Success", MessageBoxButtons.OK, MessageBoxIcon.Information);
                    }
                    catch (Exception ex)
                    {
                        MessageBox.Show($"Failed to save file: {ex.Message}", "Error", MessageBoxButtons.OK, MessageBoxIcon.Error);
                    }
                }
            }
        }

        private void selectIcuePath_Click(object sender, EventArgs e)
        {
            using (OpenFileDialog dialog = new OpenFileDialog())
            {
                dialog.Filter = "iCUE executable|iCUE.exe";
                dialog.FilterIndex = 1;
                dialog.Title = "Select iCUE.exe";
                dialog.CheckFileExists = true;
                dialog.CheckPathExists = true;

                // Start browsing from known iCUE install location
                string defaultDir = @"C:\Program Files\Corsair\CORSAIR iCUE5 Software";
                if (Directory.Exists(defaultDir))
                    dialog.InitialDirectory = defaultDir;

                if (dialog.ShowDialog() == DialogResult.OK)
                {
                    string selectedFile = Path.GetFileName(dialog.FileName);

                    if (!selectedFile.Equals("iCUE.exe", StringComparison.OrdinalIgnoreCase))
                    {
                        MessageBox.Show("Please select iCUE.exe specifically.", "Invalid file",
                            MessageBoxButtons.OK, MessageBoxIcon.Warning);
                        return;
                    }

                    Log("Selected iCUE path: " + dialog.FileName);
                    icuePathBox.Text = dialog.FileName;
                }
            }
        }

        private void selectOrgbPath_Click(object sender, EventArgs e)
        {
            using (OpenFileDialog dialog = new OpenFileDialog())
            {
                dialog.Filter = "OpenRGB executable|OpenRGB.exe";
                dialog.FilterIndex = 1;
                dialog.Title = "Select OpenRGB.exe";
                dialog.CheckFileExists = true;
                dialog.CheckPathExists = true;

                // Start browsing from disk root
                string defaultDir = @"C:\";
                if (Directory.Exists(defaultDir))
                    dialog.InitialDirectory = defaultDir;

                if (dialog.ShowDialog() == DialogResult.OK)
                {
                    string selectedFile = Path.GetFileName(dialog.FileName);

                    if (!selectedFile.Equals("OpenRGB.exe", StringComparison.OrdinalIgnoreCase))
                    {
                        MessageBox.Show("Please select OpenRGB.exe specifically.", "Invalid file",
                            MessageBoxButtons.OK, MessageBoxIcon.Warning);
                        return;
                    }

                    Log("Selected OpenRGB path: " + dialog.FileName); 
                    orgbPathBox.Text = dialog.FileName;
                }
            }
        }
    }
}
