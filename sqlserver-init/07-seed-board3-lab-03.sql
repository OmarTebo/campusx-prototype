/* CampusX Board 3 seed.
   The ESP32 smoke test publishes device_id = esp32-lab-03, node_code = node-lab-03,
   so an active Device -> Node -> Room chain must exist or telemetryService rejects the batch.
   Idempotent: safe to run more than once. */
USE CampusX;
GO

DECLARE @RoomId INT;
DECLARE @NodeTypeIdEsp32 INT;
DECLARE @DeviceTypeId INT;
DECLARE @NodeId INT;

IF NOT EXISTS (SELECT 1 FROM dbo.Rooms WHERE RoomCode = N'lab-03')
BEGIN
    INSERT INTO dbo.Rooms(RoomCode, RoomName, Capacity, LocationDetails, IsActive)
    VALUES (N'lab-03', N'Air Quality & Ventilation Lab', 30, N'CampusX Board 3 lab', 1);
END
SELECT @RoomId = RoomId FROM dbo.Rooms WHERE RoomCode = N'lab-03';

IF NOT EXISTS (SELECT 1 FROM dbo.Node_Types WHERE TypeName = N'ESP32')
    INSERT INTO dbo.Node_Types(TypeName) VALUES (N'ESP32');
SELECT @NodeTypeIdEsp32 = NodeTypeId FROM dbo.Node_Types WHERE TypeName = N'ESP32';

IF NOT EXISTS (SELECT 1 FROM dbo.Nodes WHERE NodeCode = N'node-lab-03')
BEGIN
    INSERT INTO dbo.Nodes(RoomId, NodeTypeId, NodeCode, FirmwareVersion, IsActive, ConfigJson)
    VALUES (@RoomId, @NodeTypeIdEsp32, N'node-lab-03', N'1.0.0', 1, N'{"role":"telemetry-node"}');
END
SELECT @NodeId = NodeId FROM dbo.Nodes WHERE NodeCode = N'node-lab-03';

IF NOT EXISTS (SELECT 1 FROM dbo.Device_Types WHERE TypeName = N'Telemetry Node')
    INSERT INTO dbo.Device_Types(TypeName, Category) VALUES (N'Telemetry Node', N'sensor');
SELECT @DeviceTypeId = DeviceTypeId FROM dbo.Device_Types WHERE TypeName = N'Telemetry Node';

IF NOT EXISTS (SELECT 1 FROM dbo.Devices WHERE DeviceCode = N'esp32-lab-03')
BEGIN
    INSERT INTO dbo.Devices(NodeId, DeviceTypeId, DeviceCode, DeviceName, Status, IsActive, ConfigJson)
    VALUES (@NodeId, @DeviceTypeId, N'esp32-lab-03', N'Board 3 Telemetry Node', N'online', 1,
            N'{"publishIntervalSeconds":50,"metrics":["temperature","humidity","light_intensity","motion","noise_db_avg","noise_db_peak","fan_state"]}');
END
ELSE
BEGIN
    UPDATE dbo.Devices
       SET IsActive = 1, Status = N'online'
     WHERE DeviceCode = N'esp32-lab-03';
END

PRINT 'CampusX Board 3 seed is ready (room lab-03, node node-lab-03, device esp32-lab-03).';
GO
